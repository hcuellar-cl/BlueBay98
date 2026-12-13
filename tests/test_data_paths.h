/* Locates the user's own Full CD data for tests. No game data ships with
 * BlueBay98: tests that need it exit with RG98_TEST_SKIP when it is absent,
 * and CTest reports them as skipped. */
#ifndef RG98_TEST_DATA_PATHS_H
#define RG98_TEST_DATA_PATHS_H

#include <stdio.h>
#include <stdlib.h>

#define RG98_TEST_SKIP 77

static inline const char *rg98_test_env_or_default(const char *env_name, const char *fallback)
{
    const char *env = getenv(env_name);
    if (env && env[0] != '\0') return env;
    return (fallback && fallback[0] != '\0') ? fallback : NULL;
}

static inline const char *rg98_test_cd_dir(void)
{
#ifdef RG98_DEFAULT_CD_DIR
    return rg98_test_env_or_default("RG98_FULL_CD_DIR", RG98_DEFAULT_CD_DIR);
#else
    return rg98_test_env_or_default("RG98_FULL_CD_DIR", NULL);
#endif
}

static inline const char *rg98_test_audio_dir(void)
{
#ifdef RG98_DEFAULT_AUDIO_DIR
    return rg98_test_env_or_default("RG98_CD_AUDIO_DIR", RG98_DEFAULT_AUDIO_DIR);
#else
    return rg98_test_env_or_default("RG98_CD_AUDIO_DIR", NULL);
#endif
}

#endif
