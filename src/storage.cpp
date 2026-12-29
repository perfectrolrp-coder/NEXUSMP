#include "engine/storage.hpp"
#include <stdexcept>
#include <algorithm>
#include <iostream>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif
struct sqlite3;
struct sqlite3_stmt;
namespace engine {
struct Storage::Impl {
    void* lib=nullptr;sqlite3* db=nullptr;
    int(*open_v2)(const char*,sqlite3**,int,const char*)=nullptr;
    int(*close)(sqlite3*)=nullptr;
    int(*exec)(sqlite3*,const char*,int(*)(void*,int,char**,char**),void*,char**)=nullptr;
    int(*prepare)(sqlite3*,const char*,int,sqlite3_stmt**,const char**)=nullptr;
    int(*bind)(sqlite3_stmt*,int,const char*,int,void(*)(void*))=nullptr;
    int(*step)(sqlite3_stmt*)=nullptr;
    int(*finalize)(sqlite3_stmt*)=nullptr;
    const unsigned char*(*column)(sqlite3_stmt*,int)=nullptr;
    int(*bytes)(sqlite3_stmt*,int)=nullptr;
    int(*busy)(sqlite3*,int)=nullptr;
    ~Impl(){
        if(db&&close)close(db);
#ifdef _WIN32
        if(lib)FreeLibrary(static_cast<HMODULE>(lib));
#else
        if(lib)dlclose(lib);
#endif
    }
    template<class T> void symbol(T& output,const char* name){
#ifdef _WIN32
        auto p=GetProcAddress(static_cast<HMODULE>(lib),name);
#else
        auto p=dlsym(lib,name);
#endif
        if(!p)throw std::runtime_error(std::string("SQLite missing symbol: ")+name);
        output=reinterpret_cast<T>(p);
    }
    void init(const std::string& path,const std::string& library){
#ifdef _WIN32
        lib=LoadLibraryA(library.empty()?"sqlite3.dll":library.c_str());
#else
        lib=dlopen(library.empty()?"libsqlite3.so.0":library.c_str(),RTLD_NOW|RTLD_LOCAL);
#endif
        if(!lib)throw std::runtime_error("SQLite runtime missing; set storage_library");
        symbol(open_v2,"sqlite3_open_v2");symbol(close,"sqlite3_close");symbol(exec,"sqlite3_exec");
        symbol(prepare,"sqlite3_prepare_v2");symbol(bind,"sqlite3_bind_text");symbol(step,"sqlite3_step");symbol(finalize,"sqlite3_finalize");symbol(column,"sqlite3_column_text");symbol(bytes,"sqlite3_column_bytes");symbol(busy,"sqlite3_busy_timeout");
        if(open_v2(path.c_str(),&db,2|4,nullptr)!=0)throw std::runtime_error("Cannot open storage database");
        busy(db,100);
        if(exec(db,"CREATE TABLE IF NOT EXISTS engine_kv (k TEXT PRIMARY KEY NOT NULL, v TEXT NOT NULL CHECK(length(v)<=512))",nullptr,nullptr,nullptr)!=0)throw std::runtime_error("Cannot initialize storage schema");
    }
    struct Statement{Impl& api;sqlite3_stmt* ptr=nullptr;~Statement(){if(ptr)api.finalize(ptr);} };
    bool statement(Statement& out,const char* sql,const std::string& key){
        if(prepare(db,sql,-1,&out.ptr,nullptr)!=0)return false;
        // Inputs outlive the statement; SQLITE_STATIC (null destructor).
        return bind(out.ptr,1,key.data(),static_cast<int>(key.size()),nullptr)==0;
    }
};
static bool validKey(const std::string& key){
    return !key.empty()&&key.size()<=96&&std::all_of(key.begin(),key.end(),[](unsigned char c){
        return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c==':'||c=='.'||c=='-';
    });
}
Storage::Storage()=default;
Storage::~Storage()=default;
void Storage::open(const std::string& path,const std::string& library){
    if(path.empty())return;
    auto next=std::make_unique<Impl>();next->init(path,library);impl_=std::move(next);
}
bool Storage::set(const std::string& key,const std::string& value){
    if(!impl_||!validKey(key)||value.size()>512||value.find('\0')!=std::string::npos)return false;
    auto& a=*impl_;Impl::Statement s{a};
    return a.statement(s,"INSERT INTO engine_kv(k,v) VALUES(?1,?2) ON CONFLICT(k) DO UPDATE SET v=excluded.v",key)&&a.bind(s.ptr,2,value.data(),static_cast<int>(value.size()),nullptr)==0&&a.step(s.ptr)==101;
}
std::optional<std::string> Storage::get(const std::string& key){
    if(!impl_||!validKey(key))return {};
    auto& a=*impl_;Impl::Statement s{a};
    if(!a.statement(s,"SELECT v FROM engine_kv WHERE k=?1",key)||a.step(s.ptr)!=100)return {};
    auto* value=a.column(s.ptr,0);auto n=a.bytes(s.ptr,0);
    if(!value||n<0||n>512)return {};
    return std::string(reinterpret_cast<const char*>(value),static_cast<std::size_t>(n));
}
bool Storage::erase(const std::string& key){
    if(!impl_||!validKey(key))return false;
    auto& a=*impl_;Impl::Statement s{a};
    return a.statement(s,"DELETE FROM engine_kv WHERE k=?1",key)&&a.step(s.ptr)==101;
}
}
