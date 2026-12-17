#include <stdio.h>
#include "mqtt_core.h"
int main(void) { for (unsigned i = 0; i < 7; i++) printf("%u ", mq_backoff_s(i)); printf("\n"); return 0; }
