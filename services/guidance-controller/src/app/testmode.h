#ifndef TESTMODE_H
#define TESTMODE_H

int testmode_active(void);
void testmode_command(int fd, char* args);
void testmode_heard(const char* id, const char* state, const char* value);
void testmode_closed(int fd);
void testmode_tick(void);

#endif
