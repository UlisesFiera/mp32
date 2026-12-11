# Testing Commands
docker compose ps
docker compose logs --tail=50 backend
docker compose logs -f backend

## Launching a Temporary Container without Deploying the Whole Container Again
docker compose run --rm --no-deps backend go vet ./...

# How to Test if Creating a New User Works
## Sending the Request
```bash
curl -k -X POST https://localhost:8443/api/users \
  -H 'Content-Type: application/json' \
  -d '{"name":"Ada","username":"ada","email":"ada@example.com","password":"secret123"}'
```

## Checking Insdide the DB
### New Table's Description
docker compose exec -T postgres sh -c 'psql -U "$POSTGRES_USER" -d "$POSTGRES_DB" -c "\d users"'

### Displaying the Users Database
docker compose exec -T postgres sh -c 'psql -U "$POSTGRES_USER" -d "$POSTGRES_DB" -X' <<'SQL'
SELECT id, name, username, email, created_at FROM users;
SQL

### Displaying the Sessions Database
docker compose exec -T postgres sh -c 'psql -U "$POSTGRES_USER" -d "$POSTGRES_DB" -X' <<'SQL'
SELECT token, user_id, created_at, expires_at FROM sessions;
SQL

# How to Test if the Login Works
```bash
curl -k -i -X POST https://localhost:8443/api/login -H 'Content-Type: application/json' -d '{"email":"ada@example.com","password":"secret123"}'
```
```bash
curl -k -i -X POST https://localhost:8443/api/login -H 'Content-Type: application/json' -d '{"email":"ada@example.com","password":"incorrecta"}'
```
```bash
curl -k -i -X POST https://localhost:8443/api/login -H 'Content-Type: application/json' -d '{"email":"nadie@example.com","password":"secret123"}'
```

# How to Test if the Cookie Works
```bash
curl -k -i https://localhost:8443/api/me
```
```bash
curl -k -i -c /tmp/mp32-cookies.txt -X POST https://localhost:8443/api/login -H 'Content-Type: application/json' -d '{"email":"ada@example.com","password":"secret123"}'
```
```bash
curl -k -i -b /tmp/mp32-cookies.txt https://localhost:8443/api/me
```