// Minimal host substitute for the fields used by netBlocker. Never shipped
// in the service. This does not model any PS5 log or process-reading code.
#ifndef NB_FIXTURE_FOREGROUND
#define NB_FIXTURE_FOREGROUND
#ifndef NB_FOCUS_FIXTURE
#error The host fixture cannot be used in a console build
#endif
enum { FG_STATE_CLASS_ACTIVE_RUNNING=3 };
struct fg_state_response {
    unsigned classification,confidence;
    char titleid[16];
};
int fg_state_query(struct fg_state_response *);
#endif
