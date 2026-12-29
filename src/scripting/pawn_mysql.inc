    static cell AMX_NATIVE_CALL sqlConnect(AMX* vm,const cell* p){
        if(!argc(p,5))return 0;
        auto& a=*self(vm);auto host=stringAt(vm,p[1],255),user=stringAt(vm,p[2],128),pw=stringAt(vm,p[3],256),db=stringAt(vm,p[4],128);
        if(!host||!user||!pw||!db)return 0;
        unsigned port=3306;
        if(p[5]){auto it=a.sqlOptions_.find(p[5]);if(it==a.sqlOptions_.end())return 0;port=it->second;}
        return a.mysql_.connect(*host,*user,*pw,*db,port);
    }
    static cell AMX_NATIVE_CALL sqlInitOptions(AMX* vm,const cell* p){
        if(!argc(p,0))return 0;
        auto& a=*self(vm);if(a.sqlOptions_.size()>=32)return 0;
        auto id=static_cast<cell>(a.sqlOptions_.size()+1);a.sqlOptions_[id]=3306;return id;
    }
    static cell AMX_NATIVE_CALL sqlSetOption(AMX* vm,const cell* p){
        if(!argc(p,3))return 0;
        auto& a=*self(vm);auto it=a.sqlOptions_.find(p[1]);auto* value=span(vm,p[3],1);
        if(it==a.sqlOptions_.end()||!value)return 0;
        if(p[2]==3&&*value>=1&&*value<=65535){it->second=static_cast<unsigned>(*value);return 1;}
        if((p[2]==0||p[2]==1)&&!*value)return 1; // auto reconnect/multi statements disabled
        return 0;
    }
    static cell AMX_NATIVE_CALL sqlClose(AMX* vm,const cell* p){return argc(p,1)&&self(vm)->mysql_.close(p[1]);}
    static cell AMX_NATIVE_CALL sqlErrno(AMX* vm,const cell* p){return argc(p,1)?static_cast<cell>(self(vm)->mysql_.error(p[1]).error):9002;}
    static cell AMX_NATIVE_CALL sqlPending(AMX* vm,const cell* p){return argc(p,1)?static_cast<cell>(self(vm)->mysql_.pending(p[1])):0;}
    static cell AMX_NATIVE_CALL sqlError(AMX* vm,const cell* p){
        if(!argc(p,3))return 0;
        return writeText(vm,p[1],p[2],self(vm)->mysql_.error(p[3]).message)>=0;
    }
    static cell AMX_NATIVE_CALL sqlSetCharset(AMX* vm,const cell* p){
        if(!argc(p,2))return 0;
        auto name=stringAt(vm,p[1],32);return name&&self(vm)->mysql_.setCharset(p[2],*name);
    }
    static cell AMX_NATIVE_CALL sqlGetCharset(AMX* vm,const cell* p){
        if(!argc(p,3)||p[2]<1)return 0;
        auto name=self(vm)->mysql_.charset(p[3]);
        return name&&name->size()<static_cast<std::size_t>(p[2])&&writeText(vm,p[1],p[2],*name)>=0;
    }
    static cell AMX_NATIVE_CALL sqlEscape(AMX* vm,const cell* p){
        if(!argc(p,4))return 0;
        auto s=stringAt(vm,p[1],4095);if(!s)return 0;
        auto result=self(vm)->mysql_.escape(p[4],*s);
        if(!result||p[3]<=0||result->size()>=static_cast<std::size_t>(p[3])){writeText(vm,p[2],p[3],"");return 0;}
        return writeText(vm,p[2],p[3],*result)>=0;
    }
    static cell AMX_NATIVE_CALL sqlFormat(AMX* vm,const cell* p){
        if(nargs(p)<4||p[3]<1||!self(vm)->mysql_.hasHandle(p[1]))return 0;
        auto result=formatText(vm,p,4,p[1]);
        if(!result||result->size()>=static_cast<std::size_t>(p[3])){writeText(vm,p[2],p[3],"");return 0;}
        return std::max<cell>(0,writeText(vm,p[2],p[3],*result));
    }
    cell saveSqlCache(){
        if(!sqlActive_||sqlCaches_.size()>=16||nextSqlCache_>=1000000)return 0;
        auto id=nextSqlCache_++;sqlCaches_.emplace(id,sqlActive_);return id;
    }
    static cell AMX_NATIVE_CALL sqlQuery(AMX* vm,const cell* p){
        if(!argc(p,3)||(p[3]!=0&&p[3]!=1))return 0;
        auto& a=*self(vm);auto text=stringAt(vm,p[2],8191);if(!text)return 0;
        auto result=a.mysql_.query(p[1],*text);
        if(result.error||!p[3]){a.sqlActive_.reset();return 0;}
        a.sqlActive_=std::make_shared<SqlResult>(std::move(result));
        auto id=a.saveSqlCache();if(!id)a.sqlActive_.reset();return id;
    }
    static cell AMX_NATIVE_CALL sqlTquery(AMX* vm,const cell* p){
        if(nargs(p)<4||nargs(p)>20)return 0;
        auto query=stringAt(vm,p[2],8191),cb=stringAt(vm,p[3],sNAMEMAX),fmt=stringAt(vm,p[4],16);
        if(!query||!cb||!fmt||fmt->size()!=nargs(p)-4)return 0;
        int index=0;if(!cb->empty()&&amx_FindPublic(vm,cb->c_str(),&index)!=AMX_ERR_NONE)return 0;
        if(cb->empty()&&!fmt->empty())return 0;
        std::vector<TimerArg> args;
        for(unsigned i=0;i<fmt->size();++i){
            auto kind=(*fmt)[i];
            if(kind=='s'){auto val=stringAt(vm,p[5+i],512);if(!val)return 0;args.emplace_back(std::move(*val));}
            else if(kind=='i'||kind=='d'||kind=='f'||kind=='b'||kind=='c'){auto* val=span(vm,p[5+i],1);if(!val)return 0;args.emplace_back(static_cast<std::int32_t>(*val));}
            else return 0;
        }
        return self(vm)->mysql_.enqueue(p[1],std::move(*query),std::move(*cb),std::move(args));
    }
    static cell cappedSql(std::uint64_t n){return n>2147483647ULL?2147483647:static_cast<cell>(n);}
    template<int N> static cell AMX_NATIVE_CALL sqlCount(AMX* vm,const cell* p){
        if(!argc(p,1))return 0;
        auto& a=*self(vm);auto* dst=span(vm,p[1],1);if(!dst||!a.sqlActive_)return 0;
        *dst=N==0?cappedSql(a.sqlActive_->rows.size()):N==1?cappedSql(a.sqlActive_->columns.size()):1;return 1;
    }
    static cell AMX_NATIVE_CALL sqlField(AMX* vm,const cell* p){
        auto& r=self(vm)->sqlActive_;
        if(!argc(p,3)||!r||p[1]<0||static_cast<std::size_t>(p[1])>=r->columns.size())return 0;
        auto& s=r->columns[p[1]];return p[3]>0&&s.size()<static_cast<std::size_t>(p[3])&&writeText(vm,p[2],p[3],s)>=0;
    }
    template<bool Name> static const std::optional<std::string>* sqlValue(AMX* vm,const cell* p){
        auto& r=self(vm)->sqlActive_;
        if(!r||p[1]<0||static_cast<std::size_t>(p[1])>=r->rows.size())return nullptr;
        std::size_t col;
        if constexpr(Name){
            auto key=stringAt(vm,p[2],256);if(!key)return nullptr;
            auto it=std::find(r->columns.begin(),r->columns.end(),*key);if(it==r->columns.end())return nullptr;
            col=static_cast<std::size_t>(it-r->columns.begin());
        }else{if(p[2]<0)return nullptr;col=static_cast<std::size_t>(p[2]);}
        auto& row=r->rows[p[1]];return col<row.size()?&row[col]:nullptr;
    }
    template<bool Name,int Type> static cell AMX_NATIVE_CALL sqlGet(AMX* vm,const cell* p){
        if(!argc(p,Type==0?4:3))return 0;
        auto val=sqlValue<Name>(vm,p);if(!val)return 0;
        if constexpr(Type==0){
            if(!*val||p[4]<1||(**val).find('\0')!=std::string::npos||(**val).size()>=static_cast<std::size_t>(p[4]))return 0;
            return writeText(vm,p[3],p[4],**val)>=0;
        }else{
            auto* dst=span(vm,p[3],1);if(!dst)return 0;
            if constexpr(Type==3){*dst=!val->has_value();return 1;}
            if(!*val)return 0;
            const auto& text=**val;
            if constexpr(Type==1){cell num=0;auto [end,ec]=std::from_chars(text.data(),text.data()+text.size(),num);
                if(ec!=std::errc{}||end!=text.data()+text.size())return 0;
                *dst=num;return 1;
            }else{float num=0;auto [end,ec]=std::from_chars(text.data(),text.data()+text.size(),num);
                if(ec!=std::errc{}||end!=text.data()+text.size()||!std::isfinite(num))return 0;
                *dst=std::bit_cast<cell>(num);return 1;}
        }
    }
    static cell AMX_NATIVE_CALL sqlSave(AMX* vm,const cell* p){return argc(p,0)?self(vm)->saveSqlCache():0;}
    static cell AMX_NATIVE_CALL sqlDelete(AMX* vm,const cell* p){
        if(!argc(p,1))return 0;
        auto& a=*self(vm);auto it=a.sqlCaches_.find(p[1]);if(it==a.sqlCaches_.end())return 0;
        if(a.sqlActive_==it->second)a.sqlActive_.reset();
        a.sqlCaches_.erase(it);return 1;
    }
    static cell AMX_NATIVE_CALL sqlActive(AMX* vm,const cell* p){
        if(!argc(p,1))return 0;
        auto& a=*self(vm);auto it=a.sqlCaches_.find(p[1]);if(it==a.sqlCaches_.end())return 0;
        a.sqlActive_=it->second;return 1;
    }
    static cell AMX_NATIVE_CALL sqlUnset(AMX* vm,const cell* p){if(!argc(p,0))return 0;self(vm)->sqlActive_.reset();return 1;}
    static cell AMX_NATIVE_CALL sqlAny(AMX* vm,const cell* p){return argc(p,0)&&bool(self(vm)->sqlActive_);}
    static cell AMX_NATIVE_CALL sqlValid(AMX* vm,const cell* p){return argc(p,1)&&self(vm)->sqlCaches_.contains(p[1]);}
    template<int N> static cell AMX_NATIVE_CALL sqlMeta(AMX* vm,const cell* p){
        auto& r=self(vm)->sqlActive_;if(!argc(p,0)||!r)return 0;
        return cappedSql(N==0?r->affected:N==1?r->insertId:r->warnings);
    }
    static cell AMX_NATIVE_CALL sqlQueryString(AMX* vm,const cell* p){
        auto& r=self(vm)->sqlActive_;return argc(p,2)&&r&&p[2]>0&&r->query.size()<static_cast<std::size_t>(p[2])&&writeText(vm,p[1],p[2],r->query)>=0;
    }
    static cell AMX_NATIVE_CALL sqlSetResult(AMX* vm,const cell* p){return argc(p,1)&&p[1]==0&&bool(self(vm)->sqlActive_);}
