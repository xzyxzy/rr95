#ifndef RR95_ODOMETER_BRIDGE_H
#define RR95_ODOMETER_BRIDGE_H

int rr95_distance_shown(int odometer, int remaining, int metric);
void rr95_distance_record(int draw_z, int metric);
int rr95_distance_ridden(void);

#endif
