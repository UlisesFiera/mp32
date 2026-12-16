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
### Checking Inside Postgre
docker compose exec -it postgres sh -c 'psql -U "$POSTGRES_USER" -d "$POSTGRES_DB"'
\d "DataBase" -> to check a DB
\q -> to quit

### Users' Table
docker compose exec -T postgres sh -c 'psql -U "$POSTGRES_USER" -d "$POSTGRES_DB" -c "\d users"'

### Displaying the Users' Database Content
docker compose exec -T postgres sh -c 'psql -U "$POSTGRES_USER" -d "$POSTGRES_DB" -X' <<'SQL'
SELECT id, name, username, email, created_at FROM users;
SQL

### Displaying the Sessions' Database Content
docker compose exec -T postgres sh -c 'psql -U "$POSTGRES_USER" -d "$POSTGRES_DB" -X' <<'SQL'
SELECT token, user_id, created_at, expires_at FROM sessions;
SQL

# How to Test if the Login Works
```bash
curl -k -i -X POST https://localhost:8443/api/login -H 'Content-Type: application/json' -d '{"username":"tester","password":"test1234"}'
```
```bash
curl -k -i -X POST https://localhost:8443/api/login -H 'Content-Type: application/json' -d '{"username":"tester","password":"test1234555"}'
```
```bash
curl -k -i -X POST https://localhost:8443/api/login -H 'Content-Type: application/json' -d '{"username":"testerrrr","password":"test1234"}'
```

# How to Test if the Cookie Works with Curl
curl = Client URL <br>
Is a command-line tool used to transfer data to or from a server over the internet.
Instead of opening a web browser and clicking around, developers and system administrators use `curl` in a terminal to talk directly to servers and APIs.

• -k (--insecure): Skips SSL/TLS certificate verification (helpful for self-signed certs in local testing, risky in production).

• -s (--silent): Hides the progress meter and error messages so you only get the response (or nothing if an error occurs).

• -v (--verbose): Prints the HTTP response headers along with the response body.<br>
&emsp; • > = sent to the server <br>
&emsp; • < = received from the server <br>
&emsp; • * = connection/status notes from curl itself

• -c (--cookie-jar): Saves cookies received from the server to a file after the request finishes.

• -b (--cookie): Sends cookies from a file (or a raw name=value string) with the request.

• -X (--request): Sets a custom HTTP method like POST, PUT, DELETE, or PATCH instead of GET.

• -H (--header): Adds a custom request header, such as -H "Authorization: Bearer TOKEN" or -H "Content-Type: application/json".

• -d (--data): Sends data in the request body (usually switching the request to POST by default).

```bash
curl -k -i https://localhost:8443/api/auth
```
```bash
curl -k -s -i -c /tmp/mp32-cookies.txt -X POST https://localhost:8443/api/login -H 'Content-Type: application/json' -d '{"username":"tester","password":"test1234"}'
```
```bash
cat /tmp/mp32-cookies.txt
```
```bash
curl -k -i -b /tmp/mp32-cookies.txt https://localhost:8443/api/auth
```

# How to Check the Logs from the Backend
docker compose logs

# How to Check Notifications
curl -k -s -b /tmp/mp32-cookies.txt 'https://localhost:8443/api/users?q=ad'
curl -k -s -b /tmp/mp32-cookies.txt 'https://localhost:8443/api/users'

curl -k -s -b /tmp/mp32-cookies.txt https://localhost:8443/api/friends

curl -k -s -X POST https://localhost:8443/api/users -H 'Content-Type: application/json' -d '{"name":"Linus","username":"linus","email":"linus@example.com","password":"test1234"}'
curl -k -s -b /tmp/mp32-cookies.txt -X POST https://localhost:8443/api/friends -H 'Content-Type: application/json' -d '{"username":"linus"}'
curl -k -s -b /tmp/mp32-cookies.txt -X POST https://localhost:8443/api/friends -H 'Content-Type: application/json' -d '{"username":"ada"}'

docker compose exec -T postgres sh -c 'psql -U "$POSTGRES_USER" -d "$POSTGRES_DB" -X -c "SELECT user_id, actor_id, type, payload FROM notifications ORDER BY id"'
curl -k -s -b /tmp/mp32-cookies.txt -X POST https://localhost:8443/api/friends/ada/accept

curl -k -s -b /tmp/mp32-cookies.txt https://localhost:8443/api/notifications

curl -k -s -b /tmp/mp32-cookies.txt -X POST https://localhost:8443/api/notifications/1/read -o /dev/null -w '%{http_code}\n'
curl -k -s -b /tmp/mp32-cookies.txt -X POST https://localhost:8443/api/notifications/1/read -o /dev/null -w '%{http_code}\n'
curl -k -s -b /tmp/mp32-cookies.txt -X POST https://localhost:8443/api/notifications/999/read -o /dev/null -w '%{http_code}\n'
curl -k -s -b /tmp/mp32-cookies.txt https://localhost:8443/api/notifications

# How to Check Messages
curl -k -s -b /tmp/mp32-cookies.txt https://localhost:8443/api/messages/grace
curl -k -s -b /tmp/mp32-cookies.txt https://localhost:8443/api/messages/linus

curl -k -s -b /tmp/mp32-cookies.txt https://localhost:8443/api/messages/ada

curl -k -s -b /tmp/mp32-cookies.txt -X POST https://localhost:8443/api/messages/grace -H 'Content-Type: application/json' -d '{"body":"I will bring the speaker."}'
curl -k -s -b /tmp/mp32-cookies.txt https://localhost:8443/api/messages/grace


# How to Test User Priviledges
curl -k -s -o /dev/null -w 'root create:%{http_code}\n' -b /tmp/root-cookies.txt -X POST https://localhost:8443/api/admin/users -H 'Content-Type: application/json' -d '{"name":"Store","username":"store","email":"store@example.com","password":"test1234","role":"enterprise"}'
curl -k -s -c /tmp/store-cookies.txt -o /dev/null -w 'store login:%{http_code}\n' -X POST https://localhost:8443/api/login -H 'Content-Type: application/json' -d '{"username":"store","password":"test1234"}'
curl -k -s -b /tmp/store-cookies.txt -o /dev/null -w 'store collection:%{http_code}\n' https://localhost:8443/api/collection
curl -k -s -b /tmp/store-cookies.txt -o /dev/null -w 'store admin:%{http_code}\n' -X POST https://localhost:8443/api/admin/users -H 'Content-Type: application/json' -d '{"name":"X","username":"x","email":"x@example.com","password":"test1234","role":"root"}'