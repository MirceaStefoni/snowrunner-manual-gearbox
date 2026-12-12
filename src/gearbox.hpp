#pragma once

namespace mg::gearbox {

void on_vehicle(void* vehicle);
void on_tick(void* vehicle, int count);
bool blocks(void* vehicle);
int expected_gear();

}
