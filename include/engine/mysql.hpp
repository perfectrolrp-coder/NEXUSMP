#pragma once
#include "engine/timers.hpp"
#include <memory>
#include <optional>
#include <string>
#include <vector>
namespace engine {
struct SqlResult {
    unsigned error=0;
    std::string message,query;
    std::vector<std::string> columns;
    std::vector<std::vector<std::optional<std::string>>> rows;
    std::uint64_t affected=0,insertId=0;
    unsigned warnings=0;
};
struct SqlDone {
    int handle=0;
    SqlResult result;
    std::string callback;
    std::vector<TimerArg> args;
};
// Main-thread API; one worker owns every Connector/C handle.
class Mysql {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    Mysql();
    ~Mysql();
    Mysql(const Mysql&)=delete;
    Mysql& operator=(const Mysql&)=delete;
    bool open(const std::string& library); // loads connector, does not establish a DB connection
    bool available() const;
    bool hasHandle(int handle) const;
    bool setCharset(int handle,const std::string& name);
    std::optional<std::string> charset(int handle);
    int connect(std::string host,std::string user,std::string password,std::string db,unsigned port);
    bool close(int handle);
    SqlResult query(int handle,std::string query);
    std::optional<std::string> escape(int handle,std::string value);
    bool enqueue(int handle,std::string query,std::string callback,std::vector<TimerArg> args);
    std::optional<SqlDone> poll();
    SqlResult error(int handle) const;
    unsigned pending(int handle) const;
    void stop();
};
}
