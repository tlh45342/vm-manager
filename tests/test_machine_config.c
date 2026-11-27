#include "machine_config.h"
#include <stdio.h>
#include <string.h>

int main(void)
{
    vm_machine_config_t c;
    char err[256];
    const char *path = "build/test-machine.ini";
    vm_machine_config_defaults(&c);
    snprintf(c.name, sizeof(c.name), "phase1-test");
    snprintf(c.ide0_master, sizeof(c.ide0_master), "disk0.img");
    snprintf(c.switch_host, sizeof(c.switch_host), "192.0.2.10");
    snprintf(c.mac, sizeof(c.mac), "02:53:59:00:02:01");
    c.switch_port = 9999;
    vm_machine_config_sync_devices(&c);
    if (c.cpu_count != 1 || c.storage_count != 1 || c.nic_count != 1) return 1;
    if (!vm_machine_config_save(path, &c, err, sizeof(err))) { puts(err); return 2; }
    memset(&c, 0, sizeof(c));
    if (!vm_machine_config_load(path, &c, err, sizeof(err))) { puts(err); return 3; }
    if (c.cpu_count != 1 || c.storage_count != 1 || c.nic_count != 1) return 4;
    if (strcmp(c.storage[0].image, "disk0.img") || strcmp(c.nics[0].mac, "02:53:59:00:02:01")) return 5;
    puts("VM Manager machine-config Phase 1: PASS");
    return 0;
}
