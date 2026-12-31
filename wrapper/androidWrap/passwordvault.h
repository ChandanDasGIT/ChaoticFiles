#pragma once
#include "network/passwords.h"

// Android only: server passwords in Android's Keystore (PasswordVault.java).
Passwords::Store passwordVault();
