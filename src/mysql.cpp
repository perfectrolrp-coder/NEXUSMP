#include "engine/mysql.hpp"
#include <condition_variable>
#include <cstring>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif
namespace engine {
namespace {
struct MYSQL;
struct MYSQL_RES;
// The Connector/C ABI defines MYSQL_FIELD.name as its first pointer.
struct MYSQL_FIELD;
constexpr unsigned unavailable=9001,invalidHandle=9002,limitError=9003;
SqlResult failure(unsigned code,std::string msg){SqlResult r;r.error=code;r.message=std::move(msg);return r;}
struct Connector {
    void* lib=nullptr;
    MYSQL*(*init)(MYSQL*)=nullptr;
    void(*close)(MYSQL*)=nullptr;
    MYSQL*(*connect)(MYSQL*,const char*,const char*,const char*,const char*,unsigned,const char*,unsigned long)=nullptr;
    int(*options)(MYSQL*,int,const void*)=nullptr;
    int(*query)(MYSQL*,const char*,unsigned long)=nullptr;
    unsigned(*errnum)(MYSQL*)=nullptr;
    const char*(*error)(MYSQL*)=nullptr;
    MYSQL_RES*(*use)(MYSQL*)=nullptr;
    unsigned(*fields)(MYSQL*)=nullptr;
    unsigned(*numFields)(MYSQL_RES*)=nullptr;
    MYSQL_FIELD*(*fetchField)(MYSQL_RES*)=nullptr;
    char**(*row)(MYSQL_RES*)=nullptr;
    unsigned long*(*lengths)(MYSQL_RES*)=nullptr;
    void(*freeResult)(MYSQL_RES*)=nullptr;
    unsigned long long(*affected)(MYSQL*)=nullptr;
    unsigned long long(*insertId)(MYSQL*)=nullptr;
    unsigned(*warnings)(MYSQL*)=nullptr;
    int(*setCharset)(MYSQL*,const char*)=nullptr;
    const char*(*charset)(MYSQL*)=nullptr;
    unsigned long(*escape)(MYSQL*,char*,const char*,unsigned long)=nullptr;
    unsigned char(*threadInit)()=nullptr;
    void(*threadEnd)()=nullptr;
    int(*libraryInit)(int,char**,char**)=nullptr;
    void(*libraryEnd)()=nullptr;
    ~Connector(){
#ifdef _WIN32
        if(lib)FreeLibrary(static_cast<HMODULE>(lib));
#else
        if(lib)dlclose(lib);
#endif
    }
    template<class T> void get(T& ptr,const char* s){
#ifdef _WIN32
        ptr=reinterpret_cast<T>(GetProcAddress(static_cast<HMODULE>(lib),s));
#else
        ptr=reinterpret_cast<T>(dlsym(lib,s));
#endif
        if(!ptr)throw std::runtime_error("Missing Connector/C symbol");
    }
    void load(const std::string& path){
#ifdef _WIN32
        lib=LoadLibraryA(path.empty()?"libmariadb.dll":path.c_str());
#else
        lib=dlopen(path.empty()?"libmariadb.so.3":path.c_str(),RTLD_NOW|RTLD_LOCAL);
#endif
        if(!lib)throw std::runtime_error("MariaDB Connector/C not available");
        get(init,"mysql_init");get(close,"mysql_close");get(connect,"mysql_real_connect");
        get(options,"mysql_options");get(query,"mysql_real_query");get(errnum,"mysql_errno");get(error,"mysql_error");
        get(use,"mysql_use_result");get(fields,"mysql_field_count");get(numFields,"mysql_num_fields");
        get(fetchField,"mysql_fetch_field");get(row,"mysql_fetch_row");get(lengths,"mysql_fetch_lengths");
        get(freeResult,"mysql_free_result");get(affected,"mysql_affected_rows");get(insertId,"mysql_insert_id");
        get(warnings,"mysql_warning_count");get(escape,"mysql_real_escape_string");
        get(setCharset,"mysql_set_character_set");get(charset,"mysql_character_set_name");
        get(threadInit,"mysql_thread_init");get(threadEnd,"mysql_thread_end");
        get(libraryInit,"mysql_server_init");get(libraryEnd,"mysql_server_end");

    }
};
}
struct Mysql::Impl {
    Connector api;
    std::thread worker;
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<std::function<void()>> jobs;
    std::deque<SqlDone> results;
    std::map<int,MYSQL*> connections; // worker only
    std::map<int,SqlResult> errors; // main only, last synchronous/completed error
    std::map<int,unsigned> counts; // main only
    int next=1;
    unsigned total=0;
    bool stopping=false;
    Impl(const std::string& path){
        api.load(path);
        std::promise<bool> initialized;auto ready=initialized.get_future();
        worker=std::thread([this,&initialized]{
            if(api.libraryInit(0,nullptr,nullptr)!=0){initialized.set_value(false);return;}
            if(api.threadInit()!=0){api.libraryEnd();initialized.set_value(false);return;}
            initialized.set_value(true);
            while(true){
                std::function<void()> task;
                {std::unique_lock lock(mutex);cv.wait(lock,[&]{return stopping||!jobs.empty();});
                 if(stopping)break;
                 task=std::move(jobs.front());jobs.pop_front();}
                task();
            }
            for(const auto& [id,db]:connections){(void)id;api.close(db);}
            connections.clear();api.threadEnd();api.libraryEnd();
        });
        if(!ready.get()){worker.join();throw std::runtime_error("Connector/C thread initialization failed");}
    }
    ~Impl(){
        {std::lock_guard lock(mutex);stopping=true;jobs.clear();}
        cv.notify_one();if(worker.joinable())worker.join();
    }
    template<class F> auto sync(F f){
        auto task=std::make_shared<std::packaged_task<decltype(f())()>>(std::move(f));
        auto result=task->get_future();
        {std::lock_guard lock(mutex);jobs.emplace_back([task]{(*task)();});}
        cv.notify_one();return result.get();
    }
    SqlResult last(MYSQL* db){
        return failure(api.errnum(db),api.error(db)?api.error(db):"Database error");
    }
    SqlResult execute(int handle,const std::string& sql){
        auto it=connections.find(handle);
        if(it==connections.end())return failure(invalidHandle,"Invalid MySQL handle");
        auto* db=it->second;
        SqlResult r;r.query=sql;
        if(api.query(db,sql.data(),static_cast<unsigned long>(sql.size()))!=0){r=last(db);r.query=sql;return r;}
        r.affected=api.affected(db);r.insertId=api.insertId(db);r.warnings=api.warnings(db);
        if(!api.fields(db))return r;
        MYSQL_RES* raw=api.use(db);
        if(!raw){r=last(db);r.query=sql;return r;}
        auto release=[&](MYSQL_RES* p){api.freeResult(p);};
        std::unique_ptr<MYSQL_RES,decltype(release)> result(raw,release);
        auto reject=[&]{auto e=failure(limitError,"Result exceeds configured bounds");e.query=sql;return e;};
        const unsigned count=api.numFields(raw);if(count>64)return reject();
        for(unsigned i=0;i<count;++i){
            auto* field=api.fetchField(raw);
            if(!field)return reject();
            const char* name=nullptr;std::memcpy(&name,field,sizeof(name));
            if(!name)return reject();
            std::string col(name);if(col.size()>256)return reject();
            r.columns.push_back(std::move(col));
        }
        std::size_t bytes=0;
        while(auto row=api.row(raw)){
            auto lengths=api.lengths(raw);if(!lengths||r.rows.size()>=512)return reject();
            std::vector<std::optional<std::string>> values;values.reserve(count);
            for(unsigned i=0;i<count;++i){
                if(!row[i]){values.emplace_back();continue;}
                if(lengths[i]>8191||bytes+lengths[i]>262144)return reject();
                bytes+=lengths[i];values.emplace_back(std::string(row[i],lengths[i]));
            }
            r.rows.push_back(std::move(values));
        }
        if(api.errnum(db)){r=last(db);r.query=sql;return r;}
        r.affected=r.rows.size();return r;
    }
};
Mysql::Mysql()=default;
Mysql::~Mysql()=default;
bool Mysql::open(const std::string& library){if(impl_)return true;try{impl_=std::make_unique<Impl>(library);return true;}catch(...){return false;}}
bool Mysql::available()const{return bool(impl_);}
bool Mysql::hasHandle(int handle)const{return impl_&&impl_->counts.contains(handle);}
bool Mysql::setCharset(int handle,const std::string& name){
    if(!hasHandle(handle)||name.empty()||name.size()>32)return false;
    for(unsigned char c:name)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'))return false;
    auto& a=*impl_;auto r=a.sync([&]{
        auto* db=a.connections.at(handle);
        if(a.api.setCharset(db,name.c_str()))return a.last(db);
        return SqlResult{};
    });
    a.errors[handle]=r;return !r.error;
}
std::optional<std::string> Mysql::charset(int handle){
    if(!hasHandle(handle))return {};
    auto& a=*impl_;return a.sync([&]()->std::optional<std::string>{
        auto* name=a.api.charset(a.connections.at(handle));
        return name?std::optional<std::string>(name):std::nullopt;
    });
}
int Mysql::connect(std::string host,std::string user,std::string password,std::string db,unsigned port){
    if(!impl_)return 0;
    auto& a=*impl_;
    if((host!="localhost"&&host!="127.0.0.1")||!port||port>65535||user.empty()||db.empty()||a.counts.size()>=8||a.next>=1000000){
        a.errors[0]=failure(invalidHandle,"Only local TCP endpoints and up to eight connections are supported");return 0;}
    auto handle=a.next++;
    auto r=a.sync([&]{
        auto* conn=a.api.init(nullptr);if(!conn)return failure(unavailable,"mysql_init failed");
        unsigned timeout=3,off=0;
        // Public Connector/C option enum: connect/read/write timeout and local-infile.
        if(a.api.options(conn,0,&timeout)||a.api.options(conn,11,&timeout)||a.api.options(conn,12,&timeout)||a.api.options(conn,8,&off)){
            auto e=failure(unavailable,"Connector option failed");a.api.close(conn);return e;
        }
        if(!a.api.connect(conn,"127.0.0.1",user.c_str(),password.c_str(),db.c_str(),port,nullptr,0)){
            auto e=a.last(conn);a.api.close(conn);return e;
        }
        a.connections.emplace(handle,conn);return SqlResult{};
    });
    if(r.error){a.errors[0]=std::move(r);return 0;}
    a.errors.erase(0);a.errors[handle]={};a.counts[handle]=0;return handle;
}
bool Mysql::close(int handle){
    if(!impl_||!impl_->counts.contains(handle)||impl_->counts.at(handle))return false;
    auto& a=*impl_;a.sync([&]{auto it=a.connections.find(handle);if(it!=a.connections.end()){a.api.close(it->second);a.connections.erase(it);}return true;});
    a.counts.erase(handle);a.errors.erase(handle);return true;
}
SqlResult Mysql::query(int handle,std::string query){
    if(!impl_)return failure(unavailable,"MySQL disabled");
    auto& a=*impl_;if(!a.counts.contains(handle))return failure(invalidHandle,"Invalid MySQL handle");
    if(query.empty()||query.size()>8191){auto e=failure(limitError,"Invalid query size");a.errors[handle]=e;return e;}
    auto r=a.sync([&]{return a.execute(handle,query);});
    auto e=failure(r.error,r.message);a.errors[handle]=std::move(e);return r;
}
std::optional<std::string> Mysql::escape(int handle,std::string value){
    if(!impl_||!impl_->counts.contains(handle)||value.size()>4095)return {};
    auto& a=*impl_;return a.sync([&]()->std::optional<std::string>{
        auto it=a.connections.find(handle);if(it==a.connections.end())return {};
        std::string dst(value.size()*2+1,'\0');
        auto n=a.api.escape(it->second,dst.data(),value.data(),static_cast<unsigned long>(value.size()));
        if(n>value.size()*2)return {};
        dst.resize(n);return dst;
    });
}
bool Mysql::enqueue(int handle,std::string query,std::string callback,std::vector<TimerArg> args){
    if(!impl_||!impl_->counts.contains(handle)||query.empty()||query.size()>8191||impl_->total>=32)return false;
    auto& a=*impl_;
    {std::lock_guard lock(a.mutex);a.jobs.emplace_back([&a,handle,query=std::move(query),callback=std::move(callback),args=std::move(args)]()mutable{
        SqlDone done;done.handle=handle;done.callback=std::move(callback);done.args=std::move(args);
        try{done.result=a.execute(handle,query);}catch(...){done.result=failure(unavailable,"Query execution failed");}
        std::lock_guard lock(a.mutex);a.results.push_back(std::move(done));
    });}
    ++a.total;++a.counts.at(handle);a.cv.notify_one();return true;
}
std::optional<SqlDone> Mysql::poll(){
    if(!impl_)return {};
    auto& a=*impl_;std::lock_guard lock(a.mutex);if(a.results.empty())return {};
    SqlDone done=std::move(a.results.front());a.results.pop_front();--a.total;--a.counts.at(done.handle);
    a.errors[done.handle]=failure(done.result.error,done.result.message);return done;
}
SqlResult Mysql::error(int handle)const{
    if(!impl_)return failure(unavailable,"MySQL disabled or Connector/C unavailable");
    auto it=impl_->errors.find(handle);return it==impl_->errors.end()?failure(invalidHandle,"Invalid MySQL handle"):it->second;
}
unsigned Mysql::pending(int handle)const{if(!impl_)return 0;auto it=impl_->counts.find(handle);return it==impl_->counts.end()?0:it->second;}
void Mysql::stop(){impl_.reset();}
}
