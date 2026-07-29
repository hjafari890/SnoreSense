# Snore Recognition System (ESP32)

A real-time audio processing project developed at the University of Oulu to detect snoring using edge computing. 

## About

This project uses an ESP32 microcontroller and a MAX I2S microphone to capture audio signals locally. Instead of streaming audio to a server, the device runs a lightweight machine learning model (via ESP-NN) to classify audio events in real-time, focusing on snore detection.

## Hardware & Tools
- **Microcontroller:** ESP32
- **Microphone:** MAX I2S Digital Mic
- **Framework:** ESP-IDF (C/C++)
- **ML Inference:** ESP-NN for local classification

This approach ensures privacy by processing audio on-device and demonstrates how to deploy machine learning models on resource-constrained embedded systems.
