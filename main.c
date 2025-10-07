#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <sys/socket.h>

#define COLON ':'
#define handle_error(msg) \
  do{                     \
    perror(msg);          \
    exit(1);              \
  }while(0) 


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

ParseResult parse_addr(char *addr,IPAddress* ipaddr){
  IPv4 ipv4 = {0};
  uint32_t u32_host; 

  int rc = parse_ipv4(addr,ipv4.fields,&ipv4.port);
  if (rc != PARSE_OK){
    return rc;
  }
  u32_host = ((uint32_t)ipv4.fields[0] << 24) |
             ((uint32_t)ipv4.fields[1] << 16) |
             ((uint32_t)ipv4.fields[2] << 8)  |
             ((uint32_t)ipv4.fields[3]);

  ipaddr->port = htons(ipv4.port);
  ipaddr->addr = htonl(u32_host);
  return PARSE_OK;
}

// GET / HTTP/1.1\r\n
char *read_line(char *msg,char **nextptr){
  char *start = msg;
  char *end = msg;

  if(*end == '\0') return NULL;

  while(*end != '\r' && *end != '\0')
    end++;

  if(*(++end) != '\n' || *end == '\0') return NULL;
  
  ptrdiff_t len = end - start;

  char *line = malloc(len);
  if (!line) return NULL;

  memcpy(line,start,len - 1);
  line[len-1] = '\0';

  if (*end == '\n')
    end++;
  *nextptr = end;
  return line;
}



void read_request(char *req){
  char *fl = read_line(req,&req);
  if (!fl) fprintf(stderr, "fl :null");
  printf("msg: %s\n",fl);
}

void listen_and_serve(char *addr){
  IPAddress ipaddr = {0};
  int rc = parse_addr(addr, &ipaddr);

  switch(rc){
    case PARSE_ERR_LEADING_ZERO:
      handle_error("error: IPAddress octet leading by zero ");
    case PARSE_ERR_DIGIT_GT_255:
      handle_error("error: IPv4 address greater than 255");
    case PARSE_ERR_INVALID_IPV4:
      handle_error("error: Invalid IPv4 address");
    case PARSE_ERR_INVALID_PORT:
      handle_error("error: Invalid port");
    case PARSE_ERR_MISSING_PORT:
      handle_error("error: Missing port");
    case PARSE_ERR_HOST_TOO_LONG:
      handle_error("error: Host too long");
    default:
      break;
  }

  int sfd,cfd;
  sfd = socket(AF_INET, SOCK_STREAM, 0);
  if (sfd < 0) handle_error("socket");

  struct sockaddr_in srv_addr;
  memset(&srv_addr, 0, sizeof(srv_addr));

  srv_addr.sin_family = AF_INET;
  srv_addr.sin_port = ipaddr.port;
  srv_addr.sin_addr.s_addr = ipaddr.addr;
  
  int reuse = 1;
  if (setsockopt(sfd,  SOL_SOCKET, SO_REUSEADDR,&reuse,sizeof(reuse)) < 0) 
    handle_error("setsockopt");

  if (bind(sfd, (struct sockaddr *) &srv_addr, sizeof(srv_addr)) < 0) 
    handle_error("bind");

  if (listen(sfd, 128) < 0) 
    handle_error("listen");

  struct sockaddr_in peer_addr;
  socklen_t peer_addr_size = sizeof(peer_addr);
  char buf[4096] = {0};

  while(1){
    if ((cfd = accept(sfd,(struct sockaddr *) &peer_addr, &peer_addr_size)) < 0){
      fprintf(stderr, "failed to accept\n");
      close(cfd);
      continue;
    }
    printf("accepted connection\n");
    read(cfd,buf,sizeof(buf));
    read_request(buf);
    close(cfd);
  }
  close(sfd);
}

int main(void){
  printf("server is listening on port 1234\n");
  listen_and_serve("127.0.0.1:1234");
  return 0;
}

