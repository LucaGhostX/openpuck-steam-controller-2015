#pragma once
#define auto_init_mutex(name) int name = 0
inline void mutex_enter_blocking(int *) {}
inline void mutex_exit(int *) {}
