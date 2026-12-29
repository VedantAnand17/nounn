#pragma once

/* Why nounn-keys ended. Only EXIT_LOST may be armed again without the user: a lock, a new keyboard,
 * a sleep or a stall passes. A crash or anything unlisted stays off, and so does the panic chord. */
enum { EXIT_DONE, EXIT_LOST, EXIT_REFUSED, EXIT_PANIC, EXIT_OFF };
