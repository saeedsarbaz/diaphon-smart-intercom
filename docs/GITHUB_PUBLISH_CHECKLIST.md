# GitHub Publish Checklist

Before making the repository public:

- [ ] Search for real passwords and tokens.
- [ ] Search for private domains and IP addresses.
- [ ] Confirm all workflow JSON files use placeholders.
- [ ] Confirm firmware defaults use placeholders.
- [ ] Remove personal photos, logs, and private research dumps.
- [ ] Do not include ntfy runtime `data/`.
- [ ] Rotate any credential that was ever committed publicly.
- [ ] Add screenshots only after checking they contain no private URLs or tokens.

Suggested scan:

```bash
rg -n "password|token|secret|Basic |Bearer |YOUR_|CHANGE_ME|[0-9]+\\.[0-9]+\\.[0-9]+\\.[0-9]+"
```

`YOUR_` and `CHANGE_ME` placeholders are expected. Real values are not.

