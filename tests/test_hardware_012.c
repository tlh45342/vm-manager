#include "machine_config.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
int main(void){vm_machine_config_t a,b;char err[256],line[2048];FILE *f;int ide=0,fdc=0,video=0;
vm_machine_config_defaults(&a);snprintf(a.name,sizeof(a.name),"hardware-012");
a.ide_enabled=0;a.fdc_enabled=0;snprintf(a.ide0_master,sizeof(a.ide0_master),"unused.vhd");
a.storage_count=1;snprintf(a.storage[0].bus,sizeof(a.storage[0].bus),"ide");snprintf(a.storage[0].image,sizeof(a.storage[0].image),"unused.vhd");
snprintf(a.video_controller,sizeof(a.video_controller),"PL111");
if(!vm_machine_config_save("build/test-hardware-012.ini",&a,err,sizeof(err)))return 1;
f=fopen("build/test-hardware-012.ini","rb");if(!f)return 2;
while(fgets(line,sizeof(line),f)){if(strstr(line,"[ide0]")||strstr(line,"[storage0]"))ide=1;if(strstr(line,"[fdc]")||strstr(line,"fdc=yes"))fdc=1;if(strstr(line,"[video]"))video=1;}fclose(f);
if(ide||fdc||!video)return 3;
if(!vm_machine_config_load("build/test-hardware-012.ini",&b,err,sizeof(err)))return 4;
if(b.ide_enabled||b.fdc_enabled||strcmp(b.video_controller,"PL111"))return 5;
b.ide_enabled=1;b.fdc_enabled=1;snprintf(b.video_controller,sizeof(b.video_controller),"VirtIO-GPU");
if(!vm_machine_config_save("build/test-hardware-012.ini",&b,err,sizeof(err)))return 6;
if(!vm_machine_config_load("build/test-hardware-012.ini",&a,err,sizeof(err)))return 7;
if(!a.ide_enabled||!a.fdc_enabled||strcmp(a.video_controller,"VirtIO-GPU"))return 8;
puts("VM Manager 0.0.12 controllers and video round-trip: PASS");return 0;}
