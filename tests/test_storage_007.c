#include "machine_config.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static int fail(const char *m){puts(m);return 1;}
int main(void){
 vm_machine_config_t c,d,e;char err[256];const char *f="build/test-storage-007.ini";
 vm_machine_config_defaults(&c);
 snprintf(c.name,sizeof(c.name),"mixed-media");
 snprintf(c.architecture,sizeof(c.architecture),"x86");
 snprintf(c.ide0_master,sizeof(c.ide0_master),"disk0.vmdk");
 snprintf(c.ide1_master,sizeof(c.ide1_master),"live.iso");
 c.storage_count=3;
 snprintf(c.storage[0].type,sizeof(c.storage[0].type),"disk");
 snprintf(c.storage[0].bus,sizeof(c.storage[0].bus),"ide");
 snprintf(c.storage[0].unit,sizeof(c.storage[0].unit),"master");
 snprintf(c.storage[0].image,sizeof(c.storage[0].image),"disk0.vmdk");
 snprintf(c.storage[1].type,sizeof(c.storage[1].type),"cdrom");
 snprintf(c.storage[1].bus,sizeof(c.storage[1].bus),"ide");
 c.storage[1].controller=1;
 snprintf(c.storage[1].unit,sizeof(c.storage[1].unit),"master");
 snprintf(c.storage[1].image,sizeof(c.storage[1].image),"live.iso");
 snprintf(c.storage[2].type,sizeof(c.storage[2].type),"floppy");
 snprintf(c.storage[2].bus,sizeof(c.storage[2].bus),"floppy");
 snprintf(c.storage[2].unit,sizeof(c.storage[2].unit),"0");
 snprintf(c.storage[2].image,sizeof(c.storage[2].image),"boot.img");
 if(!vm_machine_config_save(f,&c,err,sizeof(err)))return fail(err);
 if(!vm_machine_config_load(f,&d,err,sizeof(err)))return fail(err);
 if(d.storage_count!=3)return fail("storage count");
 if(strcmp(d.storage[1].type,"cdrom")||strcmp(d.storage[1].image,"live.iso"))return fail("CD-ROM lost");
 if(strcmp(d.storage[2].bus,"floppy")||strcmp(d.storage[2].unit,"0"))return fail("floppy lost");
 if(strcmp(d.ide1_master,"live.iso"))return fail("legacy mirror lost");
 if(!vm_machine_config_save(f,&d,err,sizeof(err)))return fail(err);
 if(!vm_machine_config_load(f,&e,err,sizeof(err)))return fail(err);
 if(e.storage_count!=3||strcmp(e.storage[1].type,"cdrom"))return fail("second reopen lost media");
 puts("VM Manager 0.0.7 mixed-media round-trip: PASS");return 0;
}
