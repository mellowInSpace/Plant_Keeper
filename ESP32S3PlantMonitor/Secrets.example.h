#ifndef SECRETS_H
#define SECRETS_H

// This file is a template. 
// Copy this file to Secrets.h in the same folder and put your own WiFi details in it. 

#define WIFI_SSID     "your-network-name"
#define WIFI_PASSWORD "your-network-password"

// Firebase auth token, sent as ?auth=... on every request so a locked-down
// database still accepts the board. Use your Realtime Database secret:
//   Firebase console -> Project settings -> Service accounts ->
//   Database secrets -> show/copy the secret.
// Leave it "" to send no token (only works while the DB rules are public).
#define FIREBASE_AUTH_TOKEN ""

#endif
