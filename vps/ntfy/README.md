# Self-Hosted ntfy

Minimal Docker setup for a private ntfy server behind Caddy or Nginx.

Edit `server.yml`:

```yaml
base-url: "https://YOUR_NTFY_DOMAIN"
upstream-base-url: "https://ntfy.sh"
```

Start:

```bash
docker compose up -d
```

Create a user and allow topic access:

```bash
docker compose exec ntfy ntfy user add --role=admin YOUR_NTFY_USER
docker compose exec ntfy ntfy access YOUR_NTFY_USER diaphon-alerts rw
```

Use a token or Basic auth from n8n to publish to the topic.

