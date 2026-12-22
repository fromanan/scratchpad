#pragma once

#include <windows.h>
#include <string>

constexpr UINT_PTR RecoveryTimer = 1;

bool StartRecovery(const std::wstring &argument);
void RecoveryChanged();
void RecoveryTick();
bool FlushRecovery();
bool DiscardRecovery();
void RetireRecovery();
void ShowRecovery();
