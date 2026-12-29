    // Bounded and transactional subset: no output is written until the whole format validates.
    static cell AMX_NATIVE_CALL nexusSscanf(AMX* vm,const cell* p){
        const auto n=nargs(p);if(n<2||n>66)return 1;
        auto input=stringAt(vm,p[1],4096),format=stringAt(vm,p[2],256);
        if(!input||!format)return 1;
        struct Write {cell* dst;std::vector<cell> cells;};
        std::vector<Write> writes;
        std::size_t i=0,f=0;unsigned arg=3;char delim=0;bool skip=false,previous=false;
        auto space=[](char c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
        auto ws=[&]{while(i<input->size()&&space((*input)[i]))++i;};
        auto integer=[](std::string_view t,int base,cell& result){
            if(t.empty())return false;
            bool neg=t.front()=='-';if(neg||t.front()=='+')t.remove_prefix(1);
            if(base==16&&t.size()>2&&t[0]=='0'&&(t[1]=='x'||t[1]=='X'))t.remove_prefix(2);
            if(base==2&&t.size()>2&&t[0]=='0'&&(t[1]=='b'||t[1]=='B'))t.remove_prefix(2);
            uint64_t v=0;auto r=std::from_chars(t.data(),t.data()+t.size(),v,base);
            if(t.empty()||r.ec!=std::errc{}||r.ptr!=t.data()+t.size()||v>(neg?2147483648ULL:2147483647ULL))return false;
            result=static_cast<cell>(neg?-static_cast<int64_t>(v):static_cast<int64_t>(v));return true;
        };
        auto field=[&](char end,std::string& out){
            auto k=format->find(end,f);if(k==std::string::npos)return false;
            out=format->substr(f,k-f);f=k+1;return true;
        };
        while(f<format->size()){
            char spec=(*format)[f++];if(space(spec))continue;
            if(spec=='{'){if(skip)return 1;skip=true;continue;}
            if(spec=='}'){if(!skip)return 1;skip=false;continue;}
            if(spec=='p'){
                if(f==format->size()||(*format)[f++]!='<')return 1;
                std::string s;if(!field('>',s)||s.size()!=1)return 1;delim=s[0];previous=false;continue;
            }
            if(spec=='\''){
                std::string literal;if(!field('\'',literal))return 1;ws();
                if(input->compare(i,literal.size(),literal)!=0)return 1;
                i+=literal.size();continue;
            }
            const bool optional=spec>='A'&&spec<='Z';if(optional)spec=static_cast<char>(spec+32);
            if(std::string_view("idfsulbhxc").find(spec)==std::string_view::npos)return 1;
            std::string fallback;unsigned cap=1;
            if(optional){if(f==format->size()||(*format)[f++]!='('||!field(')',fallback))return 1;}
            if(spec=='s'){
                if(f==format->size()||(*format)[f++]!='[')return 1;
                std::string s;cell value;if(!field(']',s)||!integer(s,10,value)||value<1||value>1024)return 1;cap=static_cast<unsigned>(value);
            }
            ws();
            if(delim&&previous&&i<input->size()){
                if((*input)[i]!=delim)return 1;
                ++i;ws();
            }
            previous=true;
            std::size_t start=i;
            bool last=std::all_of(format->begin()+f,format->end(),[&](char c){return space(c)||c=='}';});
            if(spec=='s'&&last&&!delim){i=input->size();}
            else if(spec=='c'){if(i<input->size())++i;}
            else while(i<input->size()&&(delim?(*input)[i]!=delim:!space((*input)[i])))++i;
            std::string tok=input->substr(start,i-start);
            if(delim&&spec!='s'){while(!tok.empty()&&space(tok.back()))tok.pop_back();}
            const bool usedDefault=tok.empty();
            if(usedDefault){if(!optional)return 1;tok=fallback;}
            std::vector<cell> values;cell value=0;
            if(spec=='s'){
                if(tok.size()>=cap)return 1;
                values.reserve(tok.size()+1);for(unsigned char c:tok)values.push_back(c);values.push_back(0);
            }else{
                bool ok=false;
                if(spec=='f'){
                    float v=0;auto r=std::from_chars(tok.data(),tok.data()+tok.size(),v);
                    ok=r.ec==std::errc{}&&r.ptr==tok.data()+tok.size()&&std::isfinite(v);value=std::bit_cast<cell>(v);
                }else if(spec=='c'){ok=tok.size()==1;if(ok)value=static_cast<unsigned char>(tok[0]);}
                else if(spec=='l'){
                    auto t=foldAscii(tok);ok=t=="true"||t=="false"||t=="1"||t=="0";value=t=="true"||t=="1";
                }else if(spec=='u'){
                    cell id;auto& world=self(vm)->world_;
                    if(integer(tok,10,id)){ok=id>=0&&world.getById(static_cast<unsigned>(id));value=id;}
                    else{auto needle=foldAscii(tok);unsigned matches=0;for(const auto& entry:world.players()){
                        const auto& pl=entry.second;auto name=foldAscii(pl.name);
                        if(name==needle){value=static_cast<cell>(pl.id);matches=1;break;}
                        if(name.starts_with(needle)){value=static_cast<cell>(pl.id);++matches;}
                    }ok=matches==1;}
                    if(optional&&usedDefault&&integer(tok,10,id)&&id==65535){ok=true;value=id;}
                }else ok=integer(tok,spec=='b'?2:(spec=='h'||spec=='x'?16:10),value);
                if(!ok)return 1;
                values.push_back(value);
            }
            if(!skip){if(arg>n)return 1;auto* dst=span(vm,p[arg++],cap);if(!dst)return 1;writes.push_back({dst,std::move(values)});}
        }
        if(skip||arg!=n+1)return 1;
        for(auto& w:writes)std::copy(w.cells.begin(),w.cells.end(),w.dst);
        return 0;
    }
