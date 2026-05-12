# Security

This project can unlock a real building door. Treat every token as a physical
access credential.

## Never Publish

- WiFi SSID/password
- ESP32 admin password
- n8n webhook tokens
- ntfy username/password or access tokens
- backup ntfy command topic names
- VPS/VDS IP addresses you want private
- logs or screenshots containing any of the above

If a secret is pushed to a public repository, rotate it.

## Network Model

Do not port-forward the ESP32.

The intended model is:

```text
ESP32 -> outbound HTTPS poll -> command endpoint
```

not:

```text
Internet -> router port-forward -> ESP32
```

Use LAN, VPN, or the outbound n8n polling path for access.

## Physical Safety

Use optocoupler isolation for ring detection. Use relay `COM` + `NO` for
door-open dry contacts. Confirm behavior with power removed before final install.

