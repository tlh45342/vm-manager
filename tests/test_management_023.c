#include "machine_config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    vm_machine_config_t a,b;
    char err[256];
    const char *path="build/test-management-023.ini";
    FILE *f=fopen(path,"wb");
    assert(f);
    fputs("[machine]\nname=ox-test\narchitecture=t32\n[video]\ncontroller=framebuffer\n[vnc]\nenabled=true\nbind=127.0.0.1\nport=5901\n[management]\nenabled=true\nbind=127.0.0.1\nport=7002\n",f);
    assert(fclose(f)==0);
    assert(vm_machine_config_load(path,&a,err,sizeof(err)));
    assert(a.management_enabled && a.management_port==7002);
    assert(!strcmp(a.management_bind,"127.0.0.1"));
    assert(vm_machine_config_save(path,&a,err,sizeof(err)));
    assert(vm_machine_config_load(path,&b,err,sizeof(err)));
    assert(b.management_enabled && b.management_port==7002);
    assert(!strcmp(b.management_bind,"127.0.0.1"));
    assert(b.vnc_enabled && b.vnc_port==5901);
    assert(!strcmp(b.video_controller,"framebuffer"));
    vm_machine_config_defaults(&a);
    assert(!a.management_enabled && a.management_port==7001);
    remove(path);
    puts("VM Manager management/VNC round-trip: PASS");
    return 0;
}
