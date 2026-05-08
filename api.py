from fastapi import FastAPI
import paho.mqtt.client as mqtt
import ssl

app = FastAPI()

# =========================
# HiveMQ Cloud Config
# =========================

BROKER = "c2dc0425495f4effa0542e477c2a3f82.s1.eu.hivemq.cloud"
PORT = 8883
USERNAME = "udaycolive"
PASSWORD = "Colive@98"

TOPIC = "esp32/lock/cmd"
# =========================
# MQTT Setup
# =========================

mqtt_client = mqtt.Client()

mqtt_client.username_pw_set(USERNAME, PASSWORD)

# TLS required for HiveMQ Cloud
mqtt_client.tls_set(cert_reqs=ssl.CERT_NONE)

# For testing only
mqtt_client.tls_insecure_set(True)

mqtt_client.connect(BROKER, PORT, 60)

mqtt_client.loop_start()

# =========================
# API ROUTES
# =========================

@app.get("/")
def health():
    return {"status": "running"}

@app.get("/unlock")
def unlock():

    mqtt_client.publish(TOPIC, "OPEN")

    return {
        "success": True,
        "message": "Unlock command sent"
    }

@app.post("/lock")
def lock():

    mqtt_client.publish(TOPIC, "CLOSE")

    return {
        "success": True,
        "message": "Lock command sent"
    }