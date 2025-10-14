#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stddef.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <sys/socket.h>

#define COLON ':'
#define HTTP_NAME "HTTP/"
#define HTTP_NAME_LENGTH 5

#define handle_error(msg) \
  do{                     \
    perror(msg);          \
    exit(1);              \
  }while(0) 

#define handle_parse_error(msg) \
do{                     \
  fprintf(stderr,msg);          \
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

typedef struct {
  char *method;
  char *path;
  int major;
  int minor;
} RequestLine;

typedef enum ParseResult {
  PARSE_OK = 0,
  PARSE_ERR_LEADING_ZERO,
  PARSE_ERR_DIGIT_GT_255,
  PARSE_ERR_INVALID_IPV4,
  PARSE_ERR_INVALID_PORT,
  PARSE_ERR_MISSING_PORT,
  PARSE_ERR_HOST_TOO_LONG,
} ParseResult;

typedef enum {
  PARSE_HEADER_OK = 0,
  PARSE_HEADER_ERR_INVALID_METHOD,
  PARSE_HEADER_ERR_MISSING_PATH,
  PARSE_HEADER_ERR_URI_TOO_LONG,
  PARSE_HEADER_ERR_INVALID_HTTP_NAME,
  PARSE_HEADER_ERR_UNSUPPORTED_VERSION,
}ParseHeaderResult;

typedef struct{
  char *key;
  char *value;
}HTTPHeader;

typedef struct{
  HTTPHeader *items;
  size_t count;
  size_t capacity;
}Headers;

typedef struct{
  char *method;
  char *path;
  HTTPHeader *headers;
  size_t headers_len;
}Request;

#define header_append(headers,key,value)                                              \
do{                                                                                   \
  if(headers.count >= headers.capacity) {                                               \
    if(headers.capacity == 0)                                                        \
      headers.capacity = 256;                                                         \
    else                                                                             \
      headers.capacity *= 2;                                                          \
  } \
  headers.items = realloc(headers.items,headers.capacity * sizeof(*headers.items));   \
  headers.items[headers.count].key = strdup(key);                                     \
  headers.items[headers.count].value = strdup(value);                                 \
  headers.count++;                                                                    \
}while(0)

#define header_free(headers)                                                        \
do{                                                                                 \
  for(size_t i = 0; i < header.count; ++i){                                         \
    free(headers.items[i].key);                                                     \
    free(headers.items[i].value);                                                   \
  }                                                                                 \
  free(headers.items);                                                              \
  headers.count = 0;                                                                \
  headers.capacity = 0;                                                             \
}while(0);

const char *header_get(Headers *headers,const char *key) {
  for(size_t i =0; i < headers->count; ++i){
    if(strcmp(headers->items[i].key,key) == 0)
      return headers->items[i].value;
  }
  return NULL;
}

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

char *read_line(char *msg,char **nextptr){
  char *start = msg;
  char *end = msg;

  if(*end == '\0' || *end == '\r' || *end == '\n') return NULL;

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

ParseHeaderResult parse_request_line(char *fl,RequestLine *rl){
  char *method = strsep(&fl," ");
  if(!method) 
    return PARSE_HEADER_ERR_INVALID_METHOD;

  size_t method_len = strlen(method);

  rl->method = (char *)malloc(method_len + 1);
  assert(rl->method != NULL && "failed to malloc method");

  memcpy(rl->method,method,method_len);
  rl->method[method_len] = '\0';

  char *path = strsep(&fl," ");
  if(!path) 
    return PARSE_HEADER_ERR_MISSING_PATH;

  size_t path_len = strlen(path);
  if (path_len > 255) 
    return PARSE_HEADER_ERR_URI_TOO_LONG;

  rl->path = (char *)malloc(path_len + 1);
  assert(rl->path != NULL && "failed to malloc path");

  memcpy(rl->path,path,path_len);
  rl->path[path_len] = '\0';

  char *http_name = strstr(fl, HTTP_NAME);
  if(!http_name) 
    return PARSE_HEADER_ERR_INVALID_HTTP_NAME;

  char *proto_version;
  rl->major = strtol(fl+HTTP_NAME_LENGTH,&proto_version,10);

  if (*proto_version != '.') 
    return PARSE_HEADER_ERR_UNSUPPORTED_VERSION;

  rl->minor = strtol(++proto_version, NULL, 10);
  if (rl->major != 1) 
    return PARSE_HEADER_ERR_UNSUPPORTED_VERSION;

  return PARSE_HEADER_OK;
}

bool valid_host_token[256] = {
  ['0'] = true, ['1'] = true, ['2'] = true, ['3'] = true, ['4'] = true,
  ['5'] = true, ['6'] = true, ['7'] = true, ['8'] = true, ['9'] = true,

  ['a'] = true, ['b'] = true, ['c'] = true, ['d'] = true, ['e'] = true, ['f'] = true,
  ['g'] = true, ['h'] = true, ['i'] = true, ['j'] = true, ['k'] = true, ['l'] = true,
  ['m'] = true, ['n'] = true, ['o'] = true, ['p'] = true, ['q'] = true, ['r'] = true,
  ['s'] = true, ['t'] = true, ['u'] = true, ['v'] = true, ['w'] = true, ['x'] = true,
  ['y'] = true, ['z'] = true,

  ['A'] = true, ['B'] = true, ['C'] = true, ['D'] = true, ['E'] = true, ['F'] = true,
  ['G'] = true, ['H'] = true, ['I'] = true, ['J'] = true, ['K'] = true, ['L'] = true,
  ['M'] = true, ['N'] = true, ['O'] = true, ['P'] = true, ['Q'] = true, ['R'] = true,
  ['S'] = true, ['T'] = true, ['U'] = true, ['V'] = true, ['W'] = true, ['X'] = true,
  ['Y'] = true, ['Z'] = true,
  
  [':'] = true, ['.'] = true, ['~'] = true, ['-'] = true, ['_'] = true,

  };

// 127.0.0.1:9090 localhost:9090 example.com
bool valid_host_header(const char *host){
  size_t host_len = strlen(host);
  if(host_len >= 256) return false;

  for(size_t i = 0; i < host_len; ++i){
    if(!valid_host_token[(unsigned char) host[i]]) return false;
  }

  return true;
}

void parse_header(Request* request,char *req){
  Headers headers = {0};
  RequestLine *rl = (RequestLine *)malloc(sizeof(RequestLine));
  assert(rl != NULL && "failed to malloc rl");

  char *fl = read_line(req,&req);
  if (!fl) {
    free(rl);
    fprintf(stderr, "fl :null");
  }

  ParseHeaderResult rc = parse_request_line(fl,rl);
  if (rc != PARSE_HEADER_OK){
    free(rl);
    fprintf(stderr,"failed to parse request_line");
  }

  char *line;
  while((line = read_line(req,&req)) != NULL){
    char *colon = strchr(line,':');
    assert(colon != NULL && "Invalid HTTP Header");
    *colon = '\0';

    char *key = line;
    if (strchr(key, ' ') || strchr(key, '\t'))
      fprintf(stderr,"Invalid HTTP Header Key");

    char *value = colon + 2;
    header_append(headers,key,value);
    free(line);
  }

  // TODO: Multiple Host
  const char *host = header_get(&headers,"Host");
  if(!valid_host_header(host)){
    fprintf(stderr,"Invalid Host Header\n");
    exit(1);
  }


  request->method = rl->method;
  request->path = rl->path;

  free(rl);
}

void read_request(char *req){
  Request request = {0};
  parse_header(&request,req);
  printf("method : %s\n",request.method);
  

  if(strncmp(request.method,"GET",sizeof(&request.method)) == 0){
    if(strncmp(request.path,"/",sizeof(&request.path)) == 0){
      printf("Hello World\n");
    }else if(strncmp(request.path,"/test",sizeof(&request.path)) == 0){
      printf("You'are in path test\n");
    }
  }
}

void listen_and_serve(char *addr){
  IPAddress ipaddr = {0};
  int rc = parse_addr(addr, &ipaddr);

  switch(rc){
    case PARSE_ERR_LEADING_ZERO:
      handle_parse_error("error: IPAddress octet leading by zero\n");
    case PARSE_ERR_DIGIT_GT_255:
      handle_parse_error("error: IPv4 address greater than 255\n");
    case PARSE_ERR_INVALID_IPV4:
      handle_parse_error("error: Invalid IPv4 address\n");
    case PARSE_ERR_INVALID_PORT:
      handle_parse_error("error: Invalid port\n");
    case PARSE_ERR_MISSING_PORT:
      handle_parse_error("error: Missing port\n");
    case PARSE_ERR_HOST_TOO_LONG:
      handle_parse_error("error: Host too long\n");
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
  }
  close(sfd);
}

int main(void){
  printf("server is listening on port 9090\n");
  listen_and_serve("127.0.0.1:9090");
  return 0;
}

