/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_PI_MONITOR_H
#define CPM_PI_MONITOR_H
class PiStorage;
class PiNetwork;
void BindMonitor(PiStorage &storage, PiNetwork &network);
void MonitorKeys(unsigned char mods, const unsigned char keys[6]);
void MonitorTick();
unsigned MonitorControl(unsigned operation);
#endif
