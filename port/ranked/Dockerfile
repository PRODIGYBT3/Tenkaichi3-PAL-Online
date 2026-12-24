FROM python:3.12-slim
WORKDIR /app
COPY core.py server.py rewards.py rewards.json panel.html ./
ENV DATA_DIR=/data PYTHONUNBUFFERED=1
VOLUME /data
EXPOSE 8377
CMD ["python", "server.py"]
