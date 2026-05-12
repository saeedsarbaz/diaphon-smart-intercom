# iPhone ntfy Setup

Install the ntfy app on iPhone, then subscribe to two topics.

## Normal Private Alerts

```text
Server: https://YOUR_NTFY_DOMAIN
Topic:  diaphon-alerts
Login:  your ntfy username/password or token
```

This is the normal production path for ring/tamper/unlock/fault notifications.

## Backup Alerts

```text
Server: https://ntfy.sh
Topic:  diaphon-alerts
Login:  none
```

This path still works if your VPS/VDS or private ntfy server is down.

Do not subscribe to `YOUR_BACKUP_OPEN_COMMAND_TOPIC`. It is a hidden command
mailbox for the ESP32.

## iPhone Notification Settings

On iPhone:

```text
Settings -> Notifications -> ntfy
```

Enable:

```text
Allow Notifications
Sounds
Lock Screen
Banners
Time Sensitive Notifications, if available
```

If you use Focus modes, allow ntfy inside the active Focus.

