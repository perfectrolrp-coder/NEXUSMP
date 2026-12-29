#include "engine/gameplay.hpp"
#include <algorithm>
namespace engine {
bool validText(const std::string& s,std::size_t max,bool empty){
    return (empty||!s.empty())&&s.size()<=max&&std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});
}
std::string hexText(const std::string& s){
    if(s.empty())return "-";
    const char* hex="0123456789abcdef";std::string out;out.reserve(s.size()*2);
    for(unsigned char c:s){out+=hex[c>>4];out+=hex[c&15];}return out;
}
}
