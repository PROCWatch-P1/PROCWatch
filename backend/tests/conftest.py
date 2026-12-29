import os

os.environ.setdefault("DATABASE_URL", "postgresql://procwatch:procwatch@127.0.0.1/procwatch_test")
os.environ.setdefault("JWT_SECRET", "test-secret-test-secret-test-secret")
os.environ.setdefault("ADMIN_PASSWORD", "admin-test-pass")
os.environ.setdefault("VIEWER_PASSWORD", "viewer-test-pass")
os.environ["HISTORY_INTERVAL"] = "0"
