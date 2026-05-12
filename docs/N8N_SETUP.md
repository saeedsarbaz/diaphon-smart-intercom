# n8n Setup

Import both workflow files:

```text
workflows/n8n/n8n_diaphon_ntfy_workflow.json
workflows/n8n/n8n_diaphon_remote_open_polling_workflow.json
```

## Workflow 1: ESP32 Events to ntfy

Webhook path:

```text
/webhook/diaphon_event
```

The ESP32 sends:

```http
X-Diaphon-Token: CHANGE_ME_DIAPHON_TOKEN
Content-Type: application/json
```

The workflow formats the event and publishes JSON to your ntfy server:

```text
https://YOUR_NTFY_DOMAIN
topic: diaphon-alerts
```

Ring events are urgent:

```text
priority: 5
tags: bell, warning
```

## Workflow 2: Safe Remote Open

Notification action path:

```text
POST /webhook/diaphon_open_request_http
```

ESP32 command-poll path:

```text
GET /webhook/diaphon_command_poll
```

The n8n workflow stores only one short-lived command in workflow static data.
The ESP32 polls outbound and consumes the command.

## Replace Placeholders

Search the imported workflows for:

```text
YOUR_N8N_DOMAIN
YOUR_NTFY_DOMAIN
CHANGE_ME_DIAPHON_TOKEN
Basic REPLACE_WITH_BASE64_USER_PASS
```

Use the same `CHANGE_ME_DIAPHON_TOKEN` in:

- ESP32 Event Webhook Token
- ESP32 Command Poll Token
- n8n event workflow expected token
- n8n remote-open workflow command/open tokens

