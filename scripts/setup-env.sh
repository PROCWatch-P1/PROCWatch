#!/bin/sh
# Creates .env with random secrets. Run once from the repository root.
[ -e .env ] && { echo ".env already exists; not overwriting"; exit 1; }
rand() { head -c 32 /dev/urandom | od -An -tx1 | tr -d ' \n' | cut -c1-"$1"; }
umask 077
cat > .env <<END
POSTGRES_PASSWORD=$(rand 32)
JWT_SECRET=$(rand 64)
ADMIN_PASSWORD=$(rand 16)
VIEWER_PASSWORD=$(rand 16)
WEB_PORT=80
END
echo "Created .env. The sign-in passwords are inside it."
