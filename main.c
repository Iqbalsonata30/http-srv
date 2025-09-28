#include <stdio.h>
#include <string.h>
#include <assert.h>

#define COLON ':'

int last_index_bytes(char *str,char delimiter){
  for(int i = strlen(str); i >= 0; i--)
    if(str[i] == delimiter) return i;
  return -1;
}


typedef enum ParseHostResult{
  PARSE_HOST_OK = 0,
  PARSE_HOST_LEADING_BY_ZERO,
  PARSE_HOST_DIGIT_GREATER_THAN_255,
  PARSE_HOST_INVALID_IPV4,
} ParseHostResult;


//TODO localhost,ipv6,registered_name;
ParseHostResult parse_host(const char *host,int fields[4]){
  int val,pos,digit_len;
  size_t host_len = strlen(host); 

  val = pos = digit_len = 0;

  for(size_t i = 0; i < host_len; ++i){
    if(host[i] >= '0' && host[i] <= '9'){
      if(digit_len == 1 && val == 0)
        return PARSE_HOST_LEADING_BY_ZERO;
      val =  (val * 10) + (host[i] - '0');
      if(val > 255) 
        return PARSE_HOST_DIGIT_GREATER_THAN_255;
      digit_len++;
    }else if (host[i] == '.'){
      if(i == 0 || i == host_len -1 || host[i - 1] == '.')
        return PARSE_HOST_INVALID_IPV4;
      fields[pos++] = val;
      val = 0;
      digit_len = 0;
    }
  }

  if(pos != 3){
    return PARSE_HOST_INVALID_IPV4;
  }

  fields[pos] = val;
  return PARSE_HOST_OK;
}


void parse_ipv4(char *addr){
  char host[255];
  int ip[4];

  int idx = last_index_bytes(addr,COLON);
  assert(idx >= 0 && "Missing Port");

  strncpy(host, addr,idx);
  host[idx] = '\0';

  int rc = parse_host(host,ip);
  if (rc != PARSE_HOST_OK){
    fprintf(stderr,"parse host error");
  }

  for(size_t i = 0; i < 4;i++){
    printf("ip: %d\n",ip[i]);
  }

}

int main(void){
  parse_ipv4("127.0.0.1:8080");
  return 0;
}



