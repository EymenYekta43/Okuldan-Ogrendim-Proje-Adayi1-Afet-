from flask import Flask, request, jsonify
from flask_cors import CORS

app = Flask(__name__)
CORS(app)

son_alarm = {"durum": "NORMAL", "mesaj": ""}

@app.route('/deprem-uyari', methods=['POST'])
def uyari_al():
    global son_alarm
    son_alarm = request.json
    return jsonify({"status": "ok"}), 200

@app.route('/durum', methods=['GET'])
def durum_sorgula():
    return jsonify(son_alarm), 200

app.run(host='0.0.0.0', port=5000)
