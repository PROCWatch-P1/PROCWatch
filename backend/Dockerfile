FROM gcc:14-bookworm AS core
WORKDIR /core
COPY Makefile ./
COPY src src
COPY tools tools
RUN make

FROM python:3.12-slim-bookworm
WORKDIR /app/backend
COPY backend/requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt
COPY backend/app app
COPY backend/migrations migrations
COPY --from=core /core/procwatch-core /core/cpu_hog /app/
CMD ["uvicorn", "app.main:app", "--host", "0.0.0.0", "--port", "8000"]
