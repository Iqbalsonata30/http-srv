#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <arpa/inet.h>


#define COLON ':'

int last_index_bytes(char *str,char delimiter){
  for(int i = strlen(str); i >= 0; i--)
    if(str[i] == delimiter) return i;
  return -1;
}

typedef struct {
  uint16_t port;
  uint8_t fields[4];
} IPv4;

typedef struct{
  in_port_t port;
  in_addr_t addr;
} IPAddress;

typedef enum ParseResult {
  PARSE_OK = 0,
  PARSE_ERR_LEADING_ZERO,
  PARSE_ERR_DIGIT_GT_255,
  PARSE_ERR_INVALID_IPV4,
  PARSE_ERR_INVALID_PORT,
  PARSE_ERR_MISSING_PORT,
  PARSE_ERR_HOST_TOO_LONG,
} ParseResult;

//TODO localhost,ipv6,registered_name;
ParseResult parse_host(const char *host,uint8_t fields[4]){
  int val,pos,digit_len;
  size_t host_len = strlen(host); 

  val = pos = digit_len = 0;

  for(size_t i = 0; i < host_len; ++i){
    if(host[i] >= '0' && host[i] <= '9'){
      if(digit_len == 1 && val == 0)
        return PARSE_ERR_LEADING_ZERO;
      val =  (val * 10) + (host[i] - '0');
      if(val > 255) 
        return PARSE_ERR_DIGIT_GT_255;
      digit_len++;
    }else if (host[i] == '.'){
      if(i == 0 || i == host_len -1 || host[i - 1] == '.')
        return PARSE_ERR_INVALID_IPV4;
      fields[pos++] = val;
      val = 0;
      digit_len = 0;
    }else{
      return PARSE_ERR_INVALID_IPV4;
    }
  }

  if(pos != 3){
    return PARSE_ERR_INVALID_IPV4;
  }

  fields[pos] = val;
  return PARSE_OK;
}


ParseResult parse_ipv4(char *addr,uint8_t ip[4],uint16_t *port){
  char host[255];
  
  int idx = last_index_bytes(addr,COLON);
  if(idx < 0) return PARSE_ERR_MISSING_PORT;
  
  if((size_t) idx >= sizeof(host)) return PARSE_ERR_HOST_TOO_LONG;

  strncpy(host, addr,idx);
  host[idx] = '\0';

  int rc = parse_host(host,ip);
  if (rc != PARSE_OK) return rc;
  
  char *endptr;
  long port_val;

  port_val = strtol(&addr[idx + 1],&endptr, 10);
  if(*endptr != '\0' ||port_val == 0 || port_val > 65535 ) return PARSE_ERR_INVALID_PORT;

  *port = (uint16_t)port_val;

  return PARSE_OK;
}


ParseResult parse_addr(char *addr){
  IPv4 ipv4 = {0};
  IPAddress ipaddr = {0};
  uint32_t u32_host; 

  int rc = parse_ipv4(addr,ipv4.fields,&ipv4.port);
  if (rc != PARSE_OK){
    return rc;
  }

  u32_host = ((uint32_t)ipv4.fields[0] << 24) |
             ((uint32_t)ipv4.fields[1] << 16) |
             ((uint32_t)ipv4.fields[2] << 8)  |
             ((uint32_t)ipv4.fields[3]);

  ipaddr.port = htons(ipv4.port);
  ipaddr.addr = htonl(u32_host);
  return PARSE_OK;
}


int main(void){

  parse_addr("127.0.0.1:8080");
  return 0;
}



