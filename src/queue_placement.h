/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include "pico.h"
#include "pico/util/queue.h"
/* Force-included only when compiling the SDK's queue.c: these attributes apply
 * to its function definitions, without changing the installed SDK.
 * Both cores and the UART IRQ use these operations. SRAM code and memcpy reduce
 * flash-fetch latency while holding the spinlock in optimized builds.
 * Queue storage is unaffected; the other queue operations remain in flash. */
bool __no_inline_not_in_flash_func(queue_try_add)(queue_t *q, const void *data);
bool __no_inline_not_in_flash_func(queue_try_remove)(queue_t *q, void *data);
