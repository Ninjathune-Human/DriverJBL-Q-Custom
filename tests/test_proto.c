/* Tests du protocole HIDV1 (proto.h) - aucune dependance Windows. */
#include <stdio.h>
#include <string.h>
#include "proto.h"

static int echecs = 0;
#define CHECK(cond) do { if (!(cond)) { \
    printf("ECHEC ligne %d : %s\n", __LINE__, #cond); echecs++; } } while (0)

static void test_level_valid(void)
{
    CHECK(rt_level_valid(0) == 1);
    CHECK(rt_level_valid(1) == 1);
    CHECK(rt_level_valid(2) == 1);
    CHECK(rt_level_valid(3) == 1);
    CHECK(rt_level_valid(-1) == 0);
    CHECK(rt_level_valid(4) == 0);
}

static void test_build_set(void)
{
    unsigned char buf[65];
    size_t i;
    memset(buf, 0xAA, sizeof buf);
    CHECK(rt_build_sidetone_set(buf, sizeof buf, 2) == 0);
    CHECK(buf[0] == 0x5D);
    CHECK(buf[1] == 2);
    for (i = 2; i < sizeof buf; i++) CHECK(buf[i] == 0);
}

static void test_build_set_rejects(void)
{
    unsigned char buf[65];
    memset(buf, 0xAA, sizeof buf);
    CHECK(rt_build_sidetone_set(buf, sizeof buf, 4) == -1);
    CHECK(buf[0] == 0xAA);
    CHECK(rt_build_sidetone_set(buf, sizeof buf, -1) == -1);
    CHECK(buf[0] == 0xAA);
    CHECK(rt_build_sidetone_set(buf, 1, 2) == -1);
    CHECK(buf[0] == 0xAA);
}

static void test_build_get(void)
{
    unsigned char buf[65];
    size_t i;
    memset(buf, 0xAA, sizeof buf);
    CHECK(rt_build_get(buf, sizeof buf, 0x5C) == 0);
    CHECK(buf[0] == 0x5C);
    for (i = 1; i < sizeof buf; i++) CHECK(buf[i] == 0);
    CHECK(rt_build_get(buf, 1, 0x5C) == -1);
}

static void test_read_value(void)
{
    const unsigned char r[2] = { 0x5C, 3 };
    unsigned char out = 0;
    CHECK(rt_read_value(r, 2, 0x5C, &out) == 0);
    CHECK(out == 3);
    CHECK(rt_read_value(r, 2, 0x68, &out) == -1);
    CHECK(rt_read_value(r, 1, 0x5C, &out) == -1);
}

static void test_connected_event_on_off(void)
{
    const unsigned char on[2] = { 0x09, 1 };
    const unsigned char off[2] = { 0x09, 0 };
    CHECK(rt_connected_event(on, 2) == 1);
    CHECK(rt_connected_event(off, 2) == 0);
}

static void test_connected_event_other(void)
{
    const unsigned char autre[2] = { 0x5C, 1 };
    const unsigned char court[1] = { 0x09 };
    CHECK(rt_connected_event(autre, 2) == -1);
    CHECK(rt_connected_event(court, 1) == -1);
}

static void test_path_is_dongle(void)
{
    CHECK(rt_path_is_dongle(L"\\\\?\\HID#VID_0ECB&PID_203C&MI_05#...") == 1);
    CHECK(rt_path_is_dongle(L"...vid_0ecb&pid_1f46...") == 1);
    CHECK(rt_path_is_dongle(L"...VID_0ECB&PID_2069...") == 0);
    CHECK(rt_path_is_dongle(L"...VID_045E&PID_203C...") == 0);
}

static void test_run_command(void)
{
    wchar_t out[128];
    const wchar_t *exe = L"C:\\Program Files\\DriverJBL-Q Custom\\DriverJBL-Q-Custom.exe";
    CHECK(rt_run_command(out, 128, exe) == 0);
    CHECK(wcscmp(out, L"\"C:\\Program Files\\DriverJBL-Q Custom\\DriverJBL-Q-Custom.exe\"") == 0);
    CHECK(rt_run_command(out, 5, exe) == -1);
}

int main(void)
{
    test_level_valid();
    test_build_set();
    test_build_set_rejects();
    test_build_get();
    test_read_value();
    test_connected_event_on_off();
    test_connected_event_other();
    test_path_is_dongle();
    test_run_command();
    printf("%d echec(s)\n", echecs);
    return echecs ? 1 : 0;
}
