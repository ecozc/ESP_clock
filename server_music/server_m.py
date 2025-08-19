from flask import Flask
import keyboard  # Allows simulating key presses

app = Flask(__name__)

@app.route("/playpause")
def play_pause():
    keyboard.send("play/pause media")  # Simulates pressing Play/Pause media key
    print("🎵 Play/Pause command received!")
    return "Play/Pause Triggered", 200  # HTTP 200 OK Response

@app.route("/next")
def next_song():
    try:
        keyboard.send("ctrl+right")  # Try alternative key strings if needed
        print("🎵 Next track command received!")
        return "Next Track Triggered", 200
    except Exception as e:
        print("Error in /next endpoint:", e)
        return "Internal Server Error", 500

if __name__ == "__main__":
    app.run(host="0.0.0.0", port=5000)  # Run server on local network
