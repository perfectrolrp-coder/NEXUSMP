    // The compatible subset is deliberately implemented with bounded VM access.
    // All variadic arguments in Pawn are passed by reference.
    static unsigned nargs(const cell* p){return static_cast<unsigned>(p[0]/sizeof(cell));}
    static cell writeText(AMX* vm,cell address,cell capacity,std::string_view text){
        if(capacity<1||capacity>8192)return -1;
        auto* out=span(vm,address,static_cast<unsigned>(capacity));if(!out)return -1;
        auto n=std::min(text.size(),static_cast<std::size_t>(capacity-1));
        for(std::size_t i=0;i<n;++i)out[i]=static_cast<unsigned char>(text[i]);
        out[n]=0;return static_cast<cell>(n);
    }
    static std::optional<std::string> formatText(AMX* vm,const cell* p,unsigned fmtIndex,cell sqlHandle=0){
        auto fmt=stringAt(vm,p[fmtIndex],4096);if(!fmt)return {};
        std::string result;unsigned arg=fmtIndex+1;result.reserve(256);
        for(std::size_t i=0;i<fmt->size();++i){
            char c=(*fmt)[i];if(c!='%'){result+=c;continue;}
            if(++i>=fmt->size())return {};
            if((*fmt)[i]=='%'){result+='%';continue;}
            bool left=false,zero=false,plus=false;
            while(i<fmt->size()){
                char f=(*fmt)[i];if(f=='-')left=true;else if(f=='0')zero=true;else if(f=='+')plus=true;else break;++i;
            }
            unsigned width=0;while(i<fmt->size()&&(*fmt)[i]>='0'&&(*fmt)[i]<='9'){width=width*10+((*fmt)[i++]-'0');if(width>256)return {};}
            int precision=-1;
            if(i<fmt->size()&&(*fmt)[i]=='.'){precision=0;++i;while(i<fmt->size()&&(*fmt)[i]>='0'&&(*fmt)[i]<='9'){precision=precision*10+((*fmt)[i++]-'0');if(precision>256)return {};}}
            if(i>=fmt->size()||arg>nargs(p))return {};
            std::string part;char type=(*fmt)[i];
            if(type=='s'||type=='e'){
                auto value=stringAt(vm,p[arg],4096);if(!value)return {};
                if(type=='e'){if(sqlHandle<=0||width||precision>=0)return {};auto escaped=self(vm)->mysql_.escape(sqlHandle,*value);if(!escaped)return {};part=std::move(*escaped);}else part=*value;if(precision>=0&&part.size()>static_cast<std::size_t>(precision))part.resize(static_cast<std::size_t>(precision));
            }else{
                auto* value=span(vm,p[arg],1);if(!value)return {};
                std::ostringstream s;s.imbue(std::locale::classic());
                if(plus)s<<std::showpos;
                switch(type){
                    case 'd':case 'i':s<<*value;break;
                    case 'u':s<<static_cast<ucell>(*value);break;
                    case 'x':case 'X':if(type=='X')s<<std::uppercase;s<<std::hex<<static_cast<ucell>(*value);break;
                    case 'b':{ucell v=static_cast<ucell>(*value);do{part.insert(part.begin(),(v&1)?'1':'0');v>>=1;}while(v);break;}
                    case 'f':{auto v=std::bit_cast<float>(*value);if(!std::isfinite(v))return {};s<<std::fixed<<std::setprecision(precision<0?6:std::min(precision,12))<<v;break;}
                    case 'c':if(*value<1||*value>255)return {};s<<static_cast<char>(*value);break;
                    default:return {};
                }
                if(type!='b')part=s.str();
            }
            ++arg;
            if(width>part.size()){
                auto padding=width-part.size();
                if(left)part.append(padding,' ');
                else if(zero&&(part.starts_with("-")||part.starts_with("+")))part.insert(1,padding,'0');
                else part.insert(0,padding,zero&&type!='s'?'0':' ');
            }
            if(result.size()+part.size()>8191)return {};
            result+=part;
        }
        return result;
    }
    static cell AMX_NATIVE_CALL compatFormat(AMX* vm,const cell* p){
        if(nargs(p)<3)return 0;
        auto value=formatText(vm,p,3);
        if(!value){writeText(vm,p[1],p[2],"");return 0;}
        return std::max<cell>(0,writeText(vm,p[1],p[2],*value));
    }
    static cell AMX_NATIVE_CALL compatPrintf(AMX* vm,const cell* p){
        if(nargs(p)<1)return 0;
        auto value=formatText(vm,p,1);if(!value)return 0;
        std::cout<<"[pawn] ";
        for(unsigned char c:*value)std::cout.put(c<32||c==127?' ':static_cast<char>(c));
        std::cout<<'\n';return static_cast<cell>(value->size());
    }
    static cell AMX_NATIVE_CALL compatStrlen(AMX* vm,const cell* p){if(!argc(p,1))return 0;
        auto s=stringAt(vm,p[1],8191);return s?static_cast<cell>(s->size()):0;}
    static std::string foldAscii(std::string in){for(auto& c:in)if(c>='A'&&c<='Z')c=static_cast<char>(c+('a'-'A'));return in;}
    static cell AMX_NATIVE_CALL compatStrcmp(AMX* vm,const cell* p){
        if(nargs(p)<2||nargs(p)>4)return 0;
        auto a=stringAt(vm,p[1],8191),b=stringAt(vm,p[2],8191);if(!a||!b)return 0;
        if(nargs(p)>=3&&p[3]){*a=foldAscii(*a);*b=foldAscii(*b);}
        if(nargs(p)==4){if(p[4]<0)return 0;a->resize(std::min(a->size(),static_cast<std::size_t>(p[4])));b->resize(std::min(b->size(),static_cast<std::size_t>(p[4])));}
        return *a==*b?0:*a<*b?-1:1;
    }
    static cell AMX_NATIVE_CALL compatStrcat(AMX* vm,const cell* p){
        if(!argc(p,3)||p[3]<1||p[3]>8192)return 0;
        auto a=stringAt(vm,p[1],static_cast<unsigned>(p[3]-1)),b=stringAt(vm,p[2],8191);
        if(!a||!b)return 0;
        return std::max<cell>(0,writeText(vm,p[1],p[3],*a+*b));
    }
    static cell AMX_NATIVE_CALL compatStrfind(AMX* vm,const cell* p){
        if(nargs(p)<2||nargs(p)>4)return -1;
        auto a=stringAt(vm,p[1],8191),b=stringAt(vm,p[2],8191);if(!a||!b||b->empty())return -1;
        if(nargs(p)>=3&&p[3]){*a=foldAscii(*a);*b=foldAscii(*b);}
        auto start=nargs(p)==4?p[4]:0;if(start<0)return -1;
        auto pos=a->find(*b,static_cast<std::size_t>(start));return pos==std::string::npos?-1:static_cast<cell>(pos);
    }
    static cell AMX_NATIVE_CALL compatStrmid(AMX* vm,const cell* p){
        if(!argc(p,5)||p[3]<0||p[4]<p[3])return 0;
        auto src=stringAt(vm,p[2],8191);if(!src)return 0;
        auto lo=std::min(src->size(),static_cast<std::size_t>(p[3])),hi=std::min(src->size(),static_cast<std::size_t>(p[4]));
        return std::max<cell>(0,writeText(vm,p[1],p[5],std::string_view(*src).substr(lo,hi-lo)));
    }
    static cell AMX_NATIVE_CALL compatStrval(AMX* vm,const cell* p){
        if(!argc(p,1))return 0;
        auto s=stringAt(vm,p[1],8191);if(!s)return 0;
        auto start=s->find_first_not_of(" \r\n\t");if(start==std::string::npos)return 0;
        if((*s)[start]=='+')++start;
        cell v=0;
        auto [ptr,ec]=std::from_chars(s->data()+start,s->data()+s->size(),v);
        return ec==std::errc{}?v:0;
    }
    static cell AMX_NATIVE_CALL compatValstr(AMX* vm,const cell* p){
        // Standard signature has no capacity parameter; maximum 12 cells for an unpacked int.
        if(nargs(p)<2||nargs(p)>3||(nargs(p)==3&&p[3]))return 0;
        const auto s=std::to_string(p[2]);return std::max<cell>(0,writeText(vm,p[1],static_cast<cell>(s.size()+1),s));
    }
    static cell AMX_NATIVE_CALL compatTimerEx(AMX* vm,const cell* p){
        if(nargs(p)<4||nargs(p)>20||p[2]<25||p[2]>86400000||(p[3]!=0&&p[3]!=1))return 0;
        auto cb=stringAt(vm,p[1],sNAMEMAX),fmt=stringAt(vm,p[4],16);
        if(!cb||!fmt||fmt->size()!=nargs(p)-4)return 0;
        int index=0;if(amx_FindPublic(vm,cb->c_str(),&index)!=AMX_ERR_NONE)return 0;
        std::vector<TimerArg> args;
        for(unsigned i=0;i<fmt->size();++i){
            char kind=(*fmt)[i];cell addr=p[5+i];
            if(kind=='s'){auto value=stringAt(vm,addr,512);if(!value)return 0;args.emplace_back(std::move(*value));}
            else if(kind=='i'||kind=='d'||kind=='f'||kind=='b'||kind=='c'){auto* value=span(vm,addr,1);if(!value)return 0;args.emplace_back(static_cast<std::int32_t>(*value));}
            else return 0;
        }
        auto id=self(vm)->timers_.add(*cb,static_cast<unsigned>(p[2]),p[3]!=0,Clock::now(),std::move(args));
        if(id>static_cast<uint32_t>(std::numeric_limits<cell>::max())){self(vm)->timers_.cancel(id);return 0;}
        return static_cast<cell>(id);
    }
    static cell AMX_NATIVE_CALL compatTickCount(AMX*,const cell* p){
        if(!argc(p,0))return 0;
        auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
        return std::bit_cast<cell>(static_cast<ucell>(ms));
    }
    static cell AMX_NATIVE_CALL compatTime(AMX* vm,const cell* p){
        if(nargs(p)!=0&&nargs(p)!=3)return 0;
        auto now=std::time(nullptr);
        if(nargs(p)==3){
            auto* local=std::localtime(&now);if(!local)return 0;
            cell* h=span(vm,p[1],1),*m=span(vm,p[2],1),*s=span(vm,p[3],1);
            if(!h||!m||!s)return 0;
            *h=local->tm_hour;*m=local->tm_min;*s=local->tm_sec;
        }
        return static_cast<cell>(now);
    }
    static cell AMX_NATIVE_CALL compatDate(AMX* vm,const cell* p){
        if(nargs(p)!=0&&nargs(p)!=3)return 0;
        auto now=std::time(nullptr);auto* local=std::localtime(&now);if(!local)return 0;
        if(nargs(p)==3){auto* y=span(vm,p[1],1);auto* m=span(vm,p[2],1);auto* d=span(vm,p[3],1);if(!y||!m||!d)return 0;*y=local->tm_year+1900;*m=local->tm_mon+1;*d=local->tm_mday;}
        return local->tm_yday+1;
    }
    static cell AMX_NATIVE_CALL compatPlayerState(AMX* vm,const cell* p){if(!argc(p,1))return 0;
        auto* pl=player(vm,p);return !pl?0:!pl->game.alive?7:pl->vehicleId?(pl->vehicleSeat==0?2:3):1;}
    static cell AMX_NATIVE_CALL compatInVehicle(AMX* vm,const cell* p){if(!argc(p,2))return 0;
        auto* pl=player(vm,p);return pl&&pl->vehicleId&&pl->vehicleId==static_cast<unsigned>(p[2]);}
    static cell AMX_NATIVE_CALL compatAnyVehicle(AMX* vm,const cell* p){if(!argc(p,1))return 0;
        auto* pl=player(vm,p);return pl&&pl->vehicleId;}
    static cell AMX_NATIVE_CALL compatIsNpc(AMX*,const cell*){return 0;} // Native protocol only has real client sessions, no NPC support.
    static cell AMX_NATIVE_CALL compatRange(AMX* vm,const cell* p){
        if(!argc(p,5))return 0;
        auto* pl=player(vm,p);auto range=std::bit_cast<float>(p[2]);auto pos=readVector(p,3);
        return pl&&validPosition(pos)&&std::isfinite(range)&&range>=0&&range<=100000&&distanceSquared(pl->position,pos)<=range*range;
    }
    static cell AMX_NATIVE_CALL compatDistance(AMX* vm,const cell* p){
        if(!argc(p,4))return 0;
        auto* pl=player(vm,p);auto pos=readVector(p,2);
        return pl&&validPosition(pos)?std::bit_cast<cell>(std::sqrt(distanceSquared(pl->position,pos))):0;
    }
    static cell AMX_NATIVE_CALL compatPing(AMX* vm,const cell* p){if(!argc(p,1))return 0;
        auto* pl=player(vm,p);return pl?static_cast<cell>(pl->joinLatencyMs):0;}
    static cell AMX_NATIVE_CALL compatVehicleModel(AMX* vm,const cell* p){if(!argc(p,1))return 0;
        auto* v=vehicle(vm,p);return v?static_cast<cell>(v->model):0;}
    static cell AMX_NATIVE_CALL compatVehicleAngle(AMX* vm,const cell* p){if(!argc(p,2))return 0;
        auto* v=vehicle(vm,p);auto* dst=span(vm,p[2],1);if(!v||!dst)return 0;*dst=std::bit_cast<cell>(v->angle);return 1;}
    static cell AMX_NATIVE_CALL compatSetVehicleAngle(AMX* vm,const cell* p){if(!argc(p,2))return 0;
        auto* v=vehicle(vm,p);float angle=std::bit_cast<float>(p[2]);if(!v||!std::isfinite(angle)||angle<0||angle>=360)return 0;v->angle=angle;return 1;}
    static cell AMX_NATIVE_CALL compatMessage(AMX* vm,const cell* p){
        if(nargs(p)<3)return 0;
        auto* pl=player(vm,p);auto text=nargs(p)==3?stringAt(vm,p[3],200):formatText(vm,p,3);
        return pl&&text&&self(vm)->world_.message(pl->id,*text,static_cast<unsigned>(p[2]));
    }
    static cell AMX_NATIVE_CALL compatMessageAll(AMX* vm,const cell* p){
        if(nargs(p)<2)return 0;
        auto text=nargs(p)==2?stringAt(vm,p[2],200):formatText(vm,p,2);if(!text||!validText(*text,200))return 0;
        auto& w=self(vm)->world_;for(const auto& [peer,pl]:w.players())w.message(pl.id,*text,static_cast<unsigned>(p[1]));return 1;
    }
    static cell AMX_NATIVE_CALL compatShowDialog(AMX* vm,const cell* p){
        if(!argc(p,7))return 0;
        auto* pl=player(vm,p);if(!pl)return 0;
        if(p[2]==-1)return self(vm)->world_.showLegacyDialog(pl->id,-1,0,"","","","");
        auto title=stringAt(vm,p[4],64),body=stringAt(vm,p[5],4096),b1=stringAt(vm,p[6],32),b2=stringAt(vm,p[7],32);
        return title&&body&&b1&&b2&&self(vm)->world_.showLegacyDialog(pl->id,p[2],static_cast<unsigned>(p[3]),*title,*body,*b1,*b2);
    }
    static cell AMX_NATIVE_CALL compatDialogId(AMX* vm,const cell* p){if(!argc(p,1))return -1;
        auto* pl=player(vm,p);return pl&&pl->game.legacyDialog?static_cast<cell>(pl->game.legacyDialog->id):-1;}
    static cell AMX_NATIVE_CALL compatCreatePTD(AMX* vm,const cell* p){
        if(!argc(p,4))return 65535;
        auto* pl=player(vm,p);auto text=stringAt(vm,p[4],255);
        return pl&&text?static_cast<cell>(self(vm)->world_.createTextdraw(pl->id,std::bit_cast<float>(p[2]),std::bit_cast<float>(p[3]),*text)):65535;
    }
    static PlayerTextDraw* textdraw(AMX* vm,const cell* p){
        auto* pl=player(vm,p);if(!pl||p[2]<0||p[2]>=256)return nullptr;
        auto it=pl->game.textdraws.find(static_cast<unsigned>(p[2]));return it==pl->game.textdraws.end()?nullptr:&it->second;
    }
    static cell AMX_NATIVE_CALL compatDestroyPTD(AMX* vm,const cell* p){if(!argc(p,2))return 0;
        auto* pl=player(vm,p);return pl&&pl->game.textdraws.erase(static_cast<unsigned>(p[2]));}
    template<bool show>static cell AMX_NATIVE_CALL compatShowPTD(AMX* vm,const cell* p){if(!argc(p,2))return 0;
        auto* t=textdraw(vm,p);if(!t)return 0;t->shown=show;return 1;}
    static cell AMX_NATIVE_CALL compatSetPTDString(AMX* vm,const cell* p){if(nargs(p)<3)return 0;
        auto* t=textdraw(vm,p);auto value=nargs(p)==3?stringAt(vm,p[3],255):formatText(vm,p,3);if(!t||!value||!validText(*value,255,true))return 0;t->text=*value;return 1;}
    template<unsigned PlayerTextDraw::*Field,unsigned Max>static cell AMX_NATIVE_CALL compatPTDUint(AMX* vm,const cell* p){if(!argc(p,3))return 0;
        auto* t=textdraw(vm,p);auto v=static_cast<unsigned>(p[3]);if(!t||v>Max)return 0;t->*Field=v;return 1;}
    template<bool PlayerTextDraw::*Field>static cell AMX_NATIVE_CALL compatPTDBool(AMX* vm,const cell* p){if(!argc(p,3)||(p[3]!=0&&p[3]!=1))return 0;
        auto* t=textdraw(vm,p);if(!t)return 0;t->*Field=p[3]!=0;return 1;}
    template<float PlayerTextDraw::*X,float PlayerTextDraw::*Y>static cell AMX_NATIVE_CALL compatPTDPair(AMX* vm,const cell* p){if(!argc(p,4))return 0;
        auto* t=textdraw(vm,p);auto x=std::bit_cast<float>(p[3]),y=std::bit_cast<float>(p[4]);if(!t||!std::isfinite(x)||!std::isfinite(y)||std::abs(x)>4096||std::abs(y)>4096)return 0;t->*X=x;t->*Y=y;return 1;}

    static cell AMX_NATIVE_CALL compatRespawnVehicle(AMX* vm,const cell* p){return argc(p,1)&&p[1]>0&&self(vm)->world_.respawnVehicle(static_cast<unsigned>(p[1]));}
    static cell AMX_NATIVE_CALL compatVehicleHealth(AMX* vm,const cell* p){if(!argc(p,2))return 0;auto* v=vehicle(vm,p);auto* dst=span(vm,p[2],1);if(!v||!dst)return 0;*dst=std::bit_cast<cell>(v->health);return 1;}
    static cell AMX_NATIVE_CALL compatSetVehicleHealth(AMX* vm,const cell* p){if(!argc(p,2))return 0;auto* v=vehicle(vm,p);float h=std::bit_cast<float>(p[2]);if(!v||!std::isfinite(h)||h<0||h>10000)return 0;v->health=h;return 1;}
    static cell AMX_NATIVE_CALL compatVehicleColor(AMX* vm,const cell* p){if(!argc(p,3))return 0;auto* v=vehicle(vm,p);if(!v||p[2]<-1||p[2]>255||p[3]<-1||p[3]>255)return 0;v->color1=p[2];v->color2=p[3];return 1;}
