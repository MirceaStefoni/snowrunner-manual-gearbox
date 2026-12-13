#pragma once

namespace mg::game {

bool attach();
void* current_vehicle();
int max_gear(void* vehicle);
bool valid(void* vehicle);
int gear(void* vehicle);
bool automatic_mode(void* vehicle);
float power_coefficient(void* vehicle);
bool shift(void* vehicle, int gear);
void automatic(void* vehicle);
void power(void* vehicle, float coefficient);
bool reverse(void* vehicle);
bool high(void* vehicle);

}
