/*
 * net_stub.c — Clean DirectPlay 3 / WinSock Stub (TU05: 0x0040d5ce..0x0040e3ed).
 * Per approved plan (/grill-me Decision 4), legacy IPX/DirectPlay networking is
 * cleanly stubbed so multiplayer menu entries and match teardown never block or crash.
 */

#include "rg_funcs.h"
#include "rg_globals.h"

int32_t g_net_active_mode = 0; /* 0 = offline/local */
int32_t g_net_is_host     = 0;

/* VA: 0x0040dc89 */
int net_dplay_init_enum(void)
{
    g_net_active_mode = 0;
    return 0;
}

/* VA: 0x0040d9c8 */
int net_dplay_host_session(const char *player_name)
{
    (void)player_name;
    g_net_active_mode = 0;
    g_net_is_host     = 0;
    return 0;
}

/* VA: 0x0040d876 */
int net_dplay_join_session(const char *player_name)
{
    (void)player_name;
    g_net_active_mode = 0;
    g_net_is_host     = 0;
    return 0;
}

/* VA: 0x0040d7da / 0x0040da35 */
void net_dplay_send_sync(int16_t payload)
{
    (void)payload;
}

int16_t net_dplay_poll_sync(void)
{
    return 0;
}

void net_dplay_shutdown(void)
{
    g_net_active_mode = 0;
    g_net_is_host     = 0;
}
