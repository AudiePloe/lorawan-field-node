// Copy this file to secrets.h (same folder) and fill in your device keys.
// secrets.h is in .gitignore. Never commit real keys.
//
// Paste the keys exactly as your LoRaWAN console shows them (plain hex, normal
// order, MSB first). Spaces or colons are fine. The sketch does the byte-order
// flip that LMIC needs for the two EUIs, so do NOT reverse anything yourself.
#pragma once

const char* DEVEUI_HEX  = "0000000000000000";                  // 16 hex characters
const char* JOINEUI_HEX = "0000000000000000";                  // 16 hex; all zeros if your console has none
const char* APPKEY_HEX  = "00000000000000000000000000000000";  // 32 hex characters
