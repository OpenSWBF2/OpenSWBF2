#ifndef luser_number_h
#define luser_number_h

#if LUAFL_FOC
#define LUA_NUMBER	double
#define LUA_UACNUMBER	double

#define LUA_MINBUFFER	32
#else
#define LUA_NUMBER	float
#define LUA_UACNUMBER	float

#define LUA_MINBUFFER	8
#endif

#pragma warning(disable: 4996)
#pragma warning(disable: 4244)
#pragma warning(disable: 4305)

#endif
