#ifndef MIGRATION_H
#define MIGRATION_H

/* TCP port used between the VMM client and the VMM server */
#define MIGRATION_PORT 5555

/* Set by save.c when the VM state must be sent over the network */
extern int migrate_over_network;

#endif