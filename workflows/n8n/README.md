# n8n Workflows

Import both workflow JSON files:

```text
n8n_diaphon_ntfy_workflow.json
n8n_diaphon_remote_open_polling_workflow.json
```

Then replace placeholders:

```text
YOUR_N8N_DOMAIN
YOUR_NTFY_DOMAIN
CHANGE_ME_DIAPHON_TOKEN
Basic REPLACE_WITH_BASE64_USER_PASS
```

Keep only one active workflow using each webhook path:

```text
diaphon_event
diaphon_open_request
diaphon_open_request_http
diaphon_command_poll
```

The normal ring notification includes a silent `Open Door` HTTP action. The
ESP32 still opens only after it polls and consumes the queued command.

