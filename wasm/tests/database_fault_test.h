#ifndef TURBOWASM_DATABASE_FAULT_TEST_H
#define TURBOWASM_DATABASE_FAULT_TEST_H

/* Used only by the real Linux x64 database fixtures. */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

/* The host controls the test relay, not the guest or the provider.
 * The relay acknowledgement is a synchronization event only. It never
 * supplies a database result or parses the forwarded bytes. */
static void relay_control(const char *path,char command_byte,uint32_t expected) {
    struct sockaddr_un addr={0};
    assert(strlen(path)<sizeof addr.sun_path);
    addr.sun_family=AF_UNIX;
    memcpy(addr.sun_path,path,strlen(path)+1u);
    int fd=socket(AF_UNIX,SOCK_STREAM,0);
    assert(fd>=0);
    assert(connect(fd,(const struct sockaddr *)&addr,sizeof addr)==0);
    uint8_t message[5]={(uint8_t)command_byte};
    for(unsigned i=0;i<4u;++i)message[i+1u]=(uint8_t)(expected>>(8u*i));
    const size_t size=expected?sizeof message:1u;
    assert(write(fd,message,size)==(ssize_t)size);
    char reply=0;
    assert(read(fd,&reply,1u)==1&&reply=='K');
    assert(close(fd)==0);
}

#endif
