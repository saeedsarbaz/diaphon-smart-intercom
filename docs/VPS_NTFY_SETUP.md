# VPS/VDS ntfy Setup

This project uses self-hosted ntfy for the normal private notification path.

Files:

```text
vps/ntfy/docker-compose.yml
vps/ntfy/server.yml
vps/ntfy/Caddyfile.example
```

## DNS

Create an `A` record:

```text
YOUR_NTFY_DOMAIN -> YOUR_VPS_IP
```

Example:

```text
ntfy.example.com -> 203.0.113.10
```

## Start ntfy

On the VPS/VDS:

```bash
cd vps/ntfy
docker compose up -d
```

The included compose file binds ntfy locally:

```text
127.0.0.1:8093 -> container port 80
```

Put Nginx or Caddy in front of it for HTTPS.

## Caddy Example

```text
YOUR_NTFY_DOMAIN {
  reverse_proxy 127.0.0.1:8093
}
```

## Nginx Example

```nginx
server {
    listen 80;
    server_name YOUR_NTFY_DOMAIN;
    return 301 https://$host$request_uri;
}

server {
    listen 443 ssl http2;
    server_name YOUR_NTFY_DOMAIN;

    ssl_certificate /etc/letsencrypt/live/YOUR_NTFY_DOMAIN/fullchain.pem;
    ssl_certificate_key /etc/letsencrypt/live/YOUR_NTFY_DOMAIN/privkey.pem;

    location / {
        proxy_pass http://127.0.0.1:8093;
        proxy_http_version 1.1;
        proxy_set_header Host $host;
        proxy_set_header X-Forwarded-Proto $scheme;
        proxy_set_header X-Forwarded-For $proxy_add_x_forwarded_for;
    }
}
```

## ntfy Users and Access

Inside the ntfy container:

```bash
ntfy user add --role=admin YOUR_NTFY_USER
ntfy access YOUR_NTFY_USER diaphon-alerts rw
```

Use a generated token for production if possible:

```bash
ntfy token add YOUR_NTFY_USER
```

Then put the resulting token into the n8n ntfy HTTP node as:

```text
Authorization: Bearer tk_...
```

or use Basic auth:

```text
Authorization: Basic BASE64(username:password)
```

