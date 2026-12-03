// Copy this file to credentials.h (same folder) and fill in your device keys.
// credentials.h is in .gitignore. Never commit real keys.
//
// Paste the keys exactly as your LoRaWAN console shows them (plain hex, normal
// order, MSB first). Spaces or colons are fine. The firmware does the byte-order
// flip that LMIC needs for the two EUIs, so do NOT reverse anything yourself.
#pragma once

static const char* DEVEUI_HEX  = "0000000000000000";                  // 16 hex characters
static const char* JOINEUI_HEX = "0000000000000000";                  // 16 hex; all zeros if your console has none
static const char* APPKEY_HEX  = "00000000000000000000000000000000";  // 32 hex characters
