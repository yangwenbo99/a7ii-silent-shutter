#include <stdint.h>

/* Synthetic OSAL UIPC implementation for testing libsilentjni.so under the
 * camera's Android API 16 /system/bin/linker in Cortex-A9 QEMU. */

static unsigned char g_msg_buf[512];
uint32_t mock_last_alloc_q;
uint32_t mock_last_alloc_sz;
uint32_t mock_last_snd_q;
uint32_t mock_last_free_q;
uint32_t mock_last_tag;
char mock_last_cmd[300];
int mock_fail_alloc;
int mock_fail_snd;
int mock_free_called;

int osal_valloc_msg_wait(uint32_t q, void **msg, uint32_t sz, uint32_t w)
{
    (void)w;
    if (mock_fail_alloc)
        return mock_fail_alloc;
    if (sz > sizeof g_msg_buf)
        return -7;
    mock_last_alloc_q = q;
    mock_last_alloc_sz = sz;
    *msg = g_msg_buf;
    return 0;
}

int osal_snd_msg(uint32_t q, void *msg)
{
    if (msg != g_msg_buf)
        return -14;
    if (mock_fail_snd)
        return mock_fail_snd;
    mock_last_snd_q = q;
    mock_last_tag = ((uint32_t *)msg)[0];
    const char *src = (const char *)msg + 4;
    unsigned i = 0;
    while (i + 1u < sizeof mock_last_cmd && src[i]) {
        mock_last_cmd[i] = src[i];
        ++i;
    }
    mock_last_cmd[i] = '\0';
    return 0;
}

int osal_free_msg(uint32_t q, void *msg)
{
    if (msg != g_msg_buf)
        return -14;
    mock_last_free_q = q;
    mock_free_called++;
    return 0;
}
