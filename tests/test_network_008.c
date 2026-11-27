#include "machine_config.h"
#include <stdio.h>
#include <string.h>
int main(void){
 vm_machine_config_t a,b;char err[256];
 vm_machine_config_defaults(&a);
 strcpy(a.name,"network-test");strcpy(a.icon,"router");
 strcpy(a.switch_host,"127.0.0.1");a.switch_port=9999;
 strcpy(a.mac,"02:00:00:00:01:02");
 vm_machine_config_sync_devices(&a);
 strcpy(a.nics[0].network,"Development");
 a.nics[0].vni=100;
 if(!vm_machine_config_save("build/test-network-008.ini",&a,err,sizeof(err))){puts(err);return 1;}
 if(!vm_machine_config_load("build/test-network-008.ini",&b,err,sizeof(err))){puts(err);return 2;}
 if(b.nic_count!=1||strcmp(b.nics[0].network,"Development")||b.nics[0].vni!=100||strcmp(b.icon,"router"))return 3;
 if(!vm_machine_config_save("build/test-network-008.ini",&b,err,sizeof(err)))return 4;
 if(!vm_machine_config_load("build/test-network-008.ini",&a,err,sizeof(err)))return 5;
 if(a.nics[0].vni!=100||strcmp(a.nics[0].network,"Development"))return 6;
 puts("VM Manager 0.0.8 network round-trip: PASS");return 0;
}
