FROM python:3.14-slim
WORKDIR /app
COPY site site
COPY schemas schemas
COPY Code Code
RUN useradd -u 1000 -m app && mkdir /data && chown app /data
USER app
ENV ESP32_BIND=0.0.0.0 ESP32_DATA_DIR=/data
EXPOSE 8743
HEALTHCHECK CMD python -c "import urllib.request as u; u.urlopen('http://127.0.0.1:8743/api/state', timeout=5)"
CMD ["python", "-u", "site/server.py"]
