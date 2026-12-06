#ifndef EVENTS_H
#define EVENTS_H

void event_record(const char* msg);
void event_record_at(const char* ts, const char* msg);

typedef struct {
    char t[32];
    char msg[200];
} Event;
int event_count(void);
const Event* event_at(int k);

#endif
