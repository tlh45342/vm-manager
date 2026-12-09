#include "machine_config.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void set_error(char *dst, size_t n, const char *text){ if(dst&&n) snprintf(dst,n,"%s",text?text:"unknown error"); }
static char *trim(char *s){ char *e; while(*s&&isspace((unsigned char)*s))++s; e=s+strlen(s); while(e>s&&isspace((unsigned char)e[-1]))--e; *e='\0'; return s; }
static void copy_value(char *dst,size_t n,const char *src){ if(n) snprintf(dst,n,"%s",src?src:""); }
static unsigned parse_u(const char *s,unsigned fallback,unsigned max){ char *e=NULL; unsigned long v=strtoul(s,&e,10); return (e!=s&&*e=='\0'&&v<=max)?(unsigned)v:fallback; }

static void storage_set(vm_storage_device_t *d,const char *type,const char *bus,unsigned ctl,const char *unit,const char *image){
    memset(d,0,sizeof(*d)); copy_value(d->type,sizeof(d->type),type); copy_value(d->bus,sizeof(d->bus),bus); d->controller=ctl; copy_value(d->unit,sizeof(d->unit),unit); copy_value(d->image,sizeof(d->image),image);
}

void vm_machine_config_sync_devices(vm_machine_config_t *cfg)
{
    unsigned i, n;
    const char *legacy[4];
    if(!cfg) return;
    legacy[0]=cfg->ide0_master; legacy[1]=cfg->ide0_slave;
    legacy[2]=cfg->ide1_master; legacy[3]=cfg->ide1_slave;
    /* Explicit typed entries win. Only synthesize missing legacy IDE slots. */
    n=cfg->storage_count;
    for(i=0;i<4 && n<VM_MACHINE_MAX_STORAGE;i++){
        unsigned j, found=0;
        if(!legacy[i][0]) continue;
        for(j=0;j<n;j++)
            if(!strcmp(cfg->storage[j].bus,"ide") &&
               cfg->storage[j].controller==i/2 &&
               !strcmp(cfg->storage[j].unit,(i%2)?"slave":"master")) found=1;
        if(!found) storage_set(&cfg->storage[n++],"disk","ide",i/2,
                              (i%2)?"slave":"master",legacy[i]);
    }
    cfg->storage_count=n;
    /* Keep existing NIC collection when present. */
    if(!cfg->nic_count && (cfg->switch_host[0] || cfg->mac[0])){
        vm_network_device_t *nic=&cfg->nics[0]; cfg->nic_count=1;
        copy_value(nic->model,sizeof(nic->model),"t3n1");
        copy_value(nic->mac,sizeof(nic->mac),cfg->mac);
        copy_value(nic->transport,sizeof(nic->transport),"switchyard");
        copy_value(nic->remote,sizeof(nic->remote),cfg->switch_host);
        nic->dstport=cfg->switch_port?cfg->switch_port:9999u; nic->connected=1;
    }
}

void vm_machine_config_defaults(vm_machine_config_t *cfg)
{
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
    cfg->cpu_count = 1u;
    copy_value(cfg->management_bind,sizeof(cfg->management_bind),"127.0.0.1"); cfg->management_port=7001;
    copy_value(cfg->host_mode,sizeof(cfg->host_mode),"local"); copy_value(cfg->vnc_bind,sizeof(cfg->vnc_bind),"127.0.0.1"); cfg->vnc_port=5901;
    copy_value(cfg->emulator,sizeof(cfg->emulator),"native");
    cfg->ide_enabled = 1;
    cfg->fdc_enabled = 1;
    cfg->memory_mb = 256u;
    cfg->switch_port = 9999u;
    copy_value(cfg->architecture,sizeof(cfg->architecture),"t32"); copy_value(cfg->icon,sizeof(cfg->icon),"t32"); copy_value(cfg->bios,sizeof(cfg->bios),"default");
}

int vm_machine_config_load(const char *path, vm_machine_config_t *cfg,char *error,size_t error_size)
{
    FILE *fp; char line[2048],section[64]=""; unsigned lineno=0; int saw_ide=0,saw_fdc=0;
    if(!path||!cfg){set_error(error,error_size,"invalid machine configuration arguments");return 0;} vm_machine_config_defaults(cfg);
    fp=fopen(path,"rb"); if(!fp){char msg[256];snprintf(msg,sizeof(msg),"cannot open configuration: %s",strerror(errno));set_error(error,error_size,msg);return 0;}
    while(fgets(line,sizeof(line),fp)){
        char *p,*eq,*key,*value; ++lineno; p=trim(line); if(!*p||*p==';'||*p=='#')continue;
        if(*p=='['){char *r=strchr(p+1,']');if(!r)continue;*r='\0';copy_value(section,sizeof(section),trim(p+1));continue;}
        eq=strchr(p,'=');if(!eq)continue;*eq='\0';key=trim(p);value=trim(eq+1);
        if(!strcmp(section,"machine")){ if(!strcmp(key,"name"))copy_value(cfg->name,sizeof(cfg->name),value); else if(!strcmp(key,"architecture"))copy_value(cfg->architecture,sizeof(cfg->architecture),value); else if(!strcmp(key,"memory"))cfg->memory_mb=parse_u(value,cfg->memory_mb,65536u); else if(!strcmp(key,"cpus"))cfg->cpu_count=parse_u(value,cfg->cpu_count,256u); }
        else if(!strcmp(section,"emulator")){if(!strcmp(key,"engine"))copy_value(cfg->emulator,sizeof(cfg->emulator),value);else if(!strcmp(key,"snapshot"))cfg->snapshot=!strcmp(value,"1");else if(!strcmp(key,"no_reboot"))cfg->no_reboot=!strcmp(value,"1");else if(!strcmp(key,"no_shutdown"))cfg->no_shutdown=!strcmp(value,"1");}
        else if(!strcmp(section,"host")){if(!strcmp(key,"mode"))copy_value(cfg->host_mode,sizeof(cfg->host_mode),value);else if(!strcmp(key,"address"))copy_value(cfg->host_address,sizeof(cfg->host_address),value);}
        else if(!strcmp(section,"management")){if(!strcmp(key,"enabled"))cfg->management_enabled=(!strcmp(value,"true")||!strcmp(value,"yes")||!strcmp(value,"1"));else if(!strcmp(key,"bind"))copy_value(cfg->management_bind,sizeof(cfg->management_bind),value);else if(!strcmp(key,"port"))cfg->management_port=parse_u(value,0,65535);}
        else if(!strcmp(section,"vnc")){if(!strcmp(key,"enabled"))cfg->vnc_enabled=(!strcmp(value,"true")||!strcmp(value,"yes")||!strcmp(value,"1"));else if(!strcmp(key,"bind"))copy_value(cfg->vnc_bind,sizeof(cfg->vnc_bind),value);else if(!strcmp(key,"port"))cfg->vnc_port=parse_u(value,0,65535);}
        else if(!strcmp(section,"controllers")){if(!strcmp(key,"ide")){saw_ide=1;cfg->ide_enabled=(!strcmp(value,"yes")||!strcmp(value,"1"));}else if(!strcmp(key,"fdc")){saw_fdc=1;cfg->fdc_enabled=(!strcmp(value,"yes")||!strcmp(value,"1"));}}
        else if(!strcmp(section,"video")){if(!strcmp(key,"controller"))copy_value(cfg->video_controller,sizeof(cfg->video_controller),value);}
        else if(!strcmp(section,"cpu")){ if(!strcmp(key,"count"))cfg->cpu_count=parse_u(value,cfg->cpu_count,256u); }
        else if(!strcmp(section,"display")){if(!strcmp(key,"icon"))copy_value(cfg->icon,sizeof(cfg->icon),value);}
        else if(!strcmp(section,"firmware")){if(!strcmp(key,"bios"))copy_value(cfg->bios,sizeof(cfg->bios),value);}
        else if(!strcmp(section,"ide0")){saw_ide=1;cfg->ide_enabled=1;if(!strcmp(key,"master"))copy_value(cfg->ide0_master,sizeof(cfg->ide0_master),value);else if(!strcmp(key,"slave"))copy_value(cfg->ide0_slave,sizeof(cfg->ide0_slave),value);}
        else if(!strcmp(section,"ide1")){saw_ide=1;cfg->ide_enabled=1;if(!strcmp(key,"master"))copy_value(cfg->ide1_master,sizeof(cfg->ide1_master),value);else if(!strcmp(key,"slave"))copy_value(cfg->ide1_slave,sizeof(cfg->ide1_slave),value);}
        else if(!strncmp(section,"storage",7) && isdigit((unsigned char)section[7])){
            char *end=NULL; unsigned long idx=strtoul(section+7,&end,10);
            if(end && !*end && idx<VM_MACHINE_MAX_STORAGE){
                vm_storage_device_t *d=&cfg->storage[idx];
                if(cfg->storage_count<=idx) cfg->storage_count=(unsigned)idx+1;
                if(!strcmp(key,"bus") && !strcmp(value,"ide")){saw_ide=1;cfg->ide_enabled=1;}
                if(!strcmp(key,"bus") && !strcmp(value,"floppy")){saw_fdc=1;cfg->fdc_enabled=1;}
                if(!strcmp(key,"type")) copy_value(d->type,sizeof(d->type),value);
                else if(!strcmp(key,"bus")) copy_value(d->bus,sizeof(d->bus),value);
                else if(!strcmp(key,"controller")) d->controller=parse_u(value,0,1);
                else if(!strcmp(key,"unit")) copy_value(d->unit,sizeof(d->unit),value);
                else if(!strcmp(key,"image")) copy_value(d->image,sizeof(d->image),value);
            }
        }
        else if(!strncmp(section,"nic",3) && isdigit((unsigned char)section[3])){
            char *end=NULL; unsigned long idx=strtoul(section+3,&end,10);
            if(end && !*end && idx<VM_MACHINE_MAX_NICS){
                vm_network_device_t *n=&cfg->nics[idx];
                if(cfg->nic_count<=idx) cfg->nic_count=(unsigned)idx+1;
                if(!strcmp(key,"model"))copy_value(n->model,sizeof(n->model),value);
                else if(!strcmp(key,"mac"))copy_value(n->mac,sizeof(n->mac),value);
                else if(!strcmp(key,"transport"))copy_value(n->transport,sizeof(n->transport),value);
                else if(!strcmp(key,"remote"))copy_value(n->remote,sizeof(n->remote),value);
                else if(!strcmp(key,"dstport"))n->dstport=parse_u(value,9999,65535);
                else if(!strcmp(key,"vni"))n->vni=parse_u(value,0,16777215u);
                else if(!strcmp(key,"network"))copy_value(n->network,sizeof(n->network),value);
                else if(!strcmp(key,"connected"))n->connected=(!strcmp(value,"yes")||!strcmp(value,"1"));
            }
        }
        else if(!strcmp(section,"network")){if(!strcmp(key,"switch_host"))copy_value(cfg->switch_host,sizeof(cfg->switch_host),value);else if(!strcmp(key,"switch_port"))cfg->switch_port=parse_u(value,cfg->switch_port,65535u);else if(!strcmp(key,"mac"))copy_value(cfg->mac,sizeof(cfg->mac),value);}
    }
    fclose(fp); if(!saw_ide)cfg->ide_enabled=0; if(!saw_fdc)cfg->fdc_enabled=0; if(!cfg->name[0]){char msg[128];snprintf(msg,sizeof(msg),"missing [machine] name (near line %u)",lineno);set_error(error,error_size,msg);return 0;}
    vm_machine_config_sync_devices(cfg); if(error&&error_size)error[0]='\0'; return 1;
}

int vm_machine_config_save(const char *path,const vm_machine_config_t *cfg,char *error,size_t error_size)
{
    FILE *fp; unsigned i;
    if(!path||!cfg||!cfg->name[0]){set_error(error,error_size,"machine name is required");return 0;}
    fp=fopen(path,"wb");if(!fp){char msg[256];snprintf(msg,sizeof(msg),"cannot write configuration: %s",strerror(errno));set_error(error,error_size,msg);return 0;}
    /* Keep legacy sections during the migration so existing runners launch unchanged. */
    fprintf(fp,"[machine]\nname=%s\narchitecture=%s\nmemory=%u\ncpus=%u\n\n[display]\nicon=%s\n\n[firmware]\nbios=%s\n\n",cfg->name,cfg->architecture[0]?cfg->architecture:"t32",cfg->memory_mb,cfg->cpu_count?cfg->cpu_count:1u,cfg->icon[0]?cfg->icon:"t32",cfg->bios[0]?cfg->bios:"default");
    fprintf(fp,"[emulator]\nengine=%s\nsnapshot=%d\nno_reboot=%d\nno_shutdown=%d\n\n",cfg->emulator[0]?cfg->emulator:"native",cfg->snapshot,cfg->no_reboot,cfg->no_shutdown);
    fprintf(fp,"[host]\nmode=%s\naddress=%s\n\n[vnc]\nenabled=%s\nbind=%s\nport=%u\n\n",cfg->host_mode,cfg->host_address,cfg->vnc_enabled?"true":"false",cfg->vnc_bind,cfg->vnc_port);
    fprintf(fp,"[management]\nenabled=%s\nbind=%s\nport=%u\n\n",cfg->management_enabled?"true":"false",cfg->management_bind,cfg->management_port);
    if(cfg->ide_enabled)fprintf(fp,"[ide0]\nmaster=%s\nslave=%s\n\n[ide1]\nmaster=%s\nslave=%s\n\n",cfg->ide0_master,cfg->ide0_slave,cfg->ide1_master,cfg->ide1_slave);
    if(cfg->ide_enabled||cfg->fdc_enabled)fprintf(fp,"[controllers]\n%s%s\n",cfg->ide_enabled?"ide=yes\n":"",cfg->fdc_enabled?"fdc=yes\n":"");
    if(cfg->video_controller[0])fprintf(fp,"[video]\ncontroller=%s\n\n",cfg->video_controller);
    fprintf(fp,"[network]\nswitch_host=%s\nswitch_port=%u\nmac=%s\n\n",cfg->switch_host,cfg->switch_port?cfg->switch_port:9999u,cfg->mac);
    fprintf(fp,"; VM Manager 0.0.4 hardware collection view. Legacy sections above remain authoritative in Phase 1.\n");
    for(i=0;i<cfg->storage_count&&i<VM_MACHINE_MAX_STORAGE;i++){const vm_storage_device_t*d=&cfg->storage[i];if((!strcmp(d->bus,"ide")&&!cfg->ide_enabled)||(!strcmp(d->bus,"floppy")&&!cfg->fdc_enabled))continue;fprintf(fp,"\n[storage%u]\ntype=%s\nbus=%s\ncontroller=%u\nunit=%s\nimage=%s\n",i,d->type,d->bus,d->controller,d->unit,d->image);}
    for(i=0;i<cfg->nic_count&&i<VM_MACHINE_MAX_NICS;i++){const vm_network_device_t*n=&cfg->nics[i];fprintf(fp,"\n[nic%u]\nmodel=%s\nmac=%s\ntransport=%s\nremote=%s\ndstport=%u\nvni=%u\nnetwork=%s\nconnected=%s\n",i,n->model,n->mac,n->transport,n->remote,n->dstport,n->vni,n->network,n->connected?"yes":"no");}
    if(fclose(fp)!=0){set_error(error,error_size,"failed while closing configuration file");return 0;} if(error&&error_size)error[0]='\0'; return 1;
}
