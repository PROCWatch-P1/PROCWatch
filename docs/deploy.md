# Deploy on a Linux VM (public URL)

1. Get an Ubuntu VM with a public IP (a student cloud offer). Open ports 80 and 443.
2. On the VM:
   ```sh
   curl -fsSL https://get.docker.com | sudo sh
   git clone https://github.com/PROCWatch-P1/PROCWatch.git && cd PROCWatch
   sh scripts/setup-env.sh      # creates .env with random passwords
   sudo docker compose up -d --build
   curl localhost/api/health    # {"status":"ok"}
   ```
3. HTTPS (recommended, the login is otherwise sent unencrypted): point a domain at
   the VM, add `DOMAIN=your.domain` to `.env`, then
   `sudo docker compose -f docker-compose.yml -f docker-compose.https.yml up -d --build`.
4. Give the instructor the URL, the `viewer` password, and (privately) the `admin` password.

The admin account can kill processes on the VM, so use a VM that holds nothing else.

## Demo: lower a priority and show the CPU share change
```sh
sudo docker compose exec api sh -c 'taskset -c 0 /app/cpu_hog & taskset -c 0 /app/cpu_hog & wait'
```
In the browser, search `cpu_hog`: each shows about 50 %. Set one to nice 10 and it
drops to about 10 % while the other rises to about 90 %. Force-kill both afterwards.
Both hogs must run in the same container: nice values compete only inside one cgroup.

## Alternative: Render free tier (no VM)
In Render: **New -> Blueprint**, choose this repository, **Deploy**. `render.yaml` creates
the web service and database. Passwords are in the service's **Environment** tab.

Limits to state honestly in the demo:
- ProcWatch sees only the processes inside its own container, not the whole host.
- The service sleeps after 15 idle minutes; the next visit takes about a minute.
- The free database expires 30 days after creation.
- It runs unprivileged: priority can be lowered but not raised again.

Demo: sign in as `admin`, press **Start demo load**, then set one `cpu_hog` to nice 10.
