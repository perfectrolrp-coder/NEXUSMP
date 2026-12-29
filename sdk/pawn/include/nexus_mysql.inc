#if defined _nexus_mysql_included
    #endinput
#endif
#define _nexus_mysql_included
#define MYSQL_DEFAULT_HANDLE MySQL:1
#define MYSQL_INVALID_HANDLE MySQL:0
#define MYSQL_INVALID_CACHE Cache:0
#define AUTO_RECONNECT 0
#define MULTI_STATEMENTS 1
#define SERVER_PORT 3
native MySQL:mysql_connect(const host[],const user[],const password[],const database[],MySQLOpt:option_id=MySQLOpt:0);
native MySQLOpt:mysql_init_options();
native mysql_set_option(MySQLOpt:option_id,type,...);
native mysql_close(MySQL:handle=MYSQL_DEFAULT_HANDLE);
native mysql_errno(MySQL:handle=MYSQL_DEFAULT_HANDLE);
native mysql_error(destination[],max_len=sizeof(destination),MySQL:handle=MYSQL_DEFAULT_HANDLE);
native mysql_unprocessed_queries(MySQL:handle=MYSQL_DEFAULT_HANDLE);
native mysql_set_charset(const charset[],MySQL:handle=MYSQL_DEFAULT_HANDLE);
native mysql_get_charset(destination[],max_len=sizeof(destination),MySQL:handle=MYSQL_DEFAULT_HANDLE);
native mysql_escape_string(const source[],destination[],max_len=sizeof(destination),MySQL:handle=MYSQL_DEFAULT_HANDLE);
native mysql_format(MySQL:handle,output[],max_len,const format[],{MySQL,Float,_}:...);
native Cache:mysql_query(MySQL:handle,const query[],bool:use_cache=true);
native mysql_tquery(MySQL:handle,const query[],const callback[]="",const format[]="",{MySQL,Float,_}:...);
native cache_get_row_count(&destination);
native cache_get_field_count(&destination);
native cache_get_result_count(&destination);
native cache_get_field_name(field_index,destination[],max_len=sizeof(destination));
native cache_set_result(result_index);
native cache_get_value_index(row_idx,column_idx,destination[],max_len=sizeof(destination));
native cache_get_value_index_int(row_idx,column_idx,&destination);
native cache_get_value_index_bool(row_idx,column_idx,&bool:destination) = cache_get_value_index_int;
native cache_get_value_index_float(row_idx,column_idx,&Float:destination);
native cache_is_value_index_null(row_idx,column_idx,&bool:destination);
native cache_get_value_name(row_idx,const column_name[],destination[],max_len=sizeof(destination));
native cache_get_value_name_int(row_idx,const column_name[],&destination);
native cache_get_value_name_bool(row_idx,const column_name[],&bool:destination) = cache_get_value_name_int;
native cache_get_value_name_float(row_idx,const column_name[],&Float:destination);
native cache_is_value_name_null(row_idx,const column_name[],&bool:destination);
native Cache:cache_save();
native cache_delete(Cache:cache_id);
native cache_set_active(Cache:cache_id);
native cache_unset_active();
native bool:cache_is_any_active();
native bool:cache_is_valid(Cache:cache_id);
native cache_affected_rows();
native cache_insert_id();
native cache_warning_count();
native cache_get_query_string(destination[],max_len=sizeof(destination));
stock cache_num_rows(){new n;cache_get_row_count(n);return n;}
stock cache_num_fields(){new n;cache_get_field_count(n);return n;}
stock cache_num_results(){new n;cache_get_result_count(n);return n;}
forward OnQueryError(errorid,const error[],const callback[],const query[],MySQL:handle);
