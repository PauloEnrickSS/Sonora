//-------------------------------------------PONTO B
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <SPI.h>
#include <MFRC522.h>
#include <SoftwareSerial.h>
#include <DFRobotDFPlayerMini.h>
#include <ArduinoJson.h>

// --- Configurações WiFi ---
const char* ssid = "usuario;
const char* senha = "senha";

// --- Configurações MQTT ---
const char* mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;
const char* mqtt_topic = "onibus/ponto"; // mesmo tópico usado pelo Ponto A

WiFiClient espClient;
PubSubClient client(espClient);

// --- RFID ---
#define SS_PIN 5
#define RST_PIN 4
MFRC522 mfrc522(SS_PIN, RST_PIN);

// --- DFPlayer ---
//SoftwareSerial mp3Serial(1, 3); // RX = D6, TX = D7
DFRobotDFPlayerMini player;

// --- Lista de ônibus ---
struct Onibus {
  String uid;
  String id_onibus;
  int linha;
};

Onibus listaOnibus[] = {
  {"64272", "2723", 10},
  {"A254AA0", "2590", 20},
  {"424AA64", "1178", 30}
};

// --- Função para procurar ônibus pelo UID ---
// Agora normaliza UID lido e UID da lista para lowercase (como no Ponto A)
bool procurarOnibus(String uidLido, String &id_onibus, int &linha) {
  uidLido.trim();
  uidLido.toLowerCase(); // normaliza para minúsculas

  for (int i = 0; i < sizeof(listaOnibus)/sizeof(listaOnibus[0]); i++) {
    String ref = listaOnibus[i].uid;
    ref.trim();
    ref.toLowerCase();
    if (ref == uidLido) {
      id_onibus = listaOnibus[i].id_onibus;
      linha = listaOnibus[i].linha;
      return true;
    }
  }
  return false;
}

// --- Enviar comando MQTT ---
void enviarComando(String id_onibus, int linha) {
  if (!client.connected()) return;

  StaticJsonDocument<200> doc;
  doc["acao"] = "onibus_passando";
  doc["id_onibus"] = id_onibus;
  doc["linha"] = linha;
  doc["ponto"] = "B";

  char buffer[256];
  size_t n = serializeJson(doc, buffer);

  bool enviado = client.publish(mqtt_topic, buffer, n);
  Serial.print("Comando enviado? ");
  Serial.println(enviado ? "SIM" : "NAO");
  Serial.print("Payload: "); Serial.println(buffer);
}

// --- Callback MQTT ---
void callback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];

  Serial.println("\nMensagem MQTT recebida:");
  Serial.println(msg);

  StaticJsonDocument<200> doc;
  DeserializationError error = deserializeJson(doc, msg);
  if (error) {
    Serial.print("Erro JSON: "); Serial.println(error.c_str());
    return;
  }

  String acao = doc["acao"] | "";
  String ponto = doc["ponto"] | "";
  String id_onibus = doc["id_onibus"] | "";
  int linha = doc["linha"] | 0;

  ponto.trim();
  ponto.toUpperCase();
  id_onibus.trim();

  Serial.println("Detalhes da mensagem:");
  Serial.print("Acao: "); Serial.println(acao);
  Serial.print("Ponto: "); Serial.println(ponto);
  Serial.print("ID Ônibus: "); Serial.println(id_onibus);
  Serial.print("Linha: "); Serial.println(linha);

  if (acao == "onibus_passando" && ponto == "A") {
    int arquivo = 0;
    if (id_onibus == "2723") arquivo = 1;
    else if (id_onibus == "2590") arquivo = 2;
    else if (id_onibus == "1178") arquivo = 3;
    else arquivo = 7;

    player.play(arquivo);
    Serial.print("Áudio iniciado (mensagem de A): "); Serial.println(arquivo);
  }
}

// --- Reconectar MQTT ---
void reconnectMQTT() {
  while (!client.connected()) {
    Serial.print("Conectando MQTT...");
    if (client.connect("PontoB")) {
      Serial.println("Conectado!");
      client.subscribe(mqtt_topic);
      Serial.println("Inscrito no tópico: onibus/ponto");
    } else {
      Serial.print("Falha rc=");
      Serial.println(client.state());
      delay(2000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("=== Inicializando Ponto B ===");

  mp3Serial.begin(9600);
  if (!player.begin(mp3Serial)) {
    Serial.println("Erro ao inicializar DFPlayer!");
    while(true);
  }
  player.volume(25);
  Serial.println("DFPlayer OK");

  // WiFi
  WiFi.begin(ssid, senha);
  Serial.print("Conectando WiFi...");
  while(WiFi.status() != WL_CONNECTED){
    Serial.print(".");
    delay(500);
  }
  Serial.println("\nWiFi conectado! IP: ");
  Serial.println(WiFi.localIP());

  // MQTT
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
  reconnectMQTT();

  // RFID
  SPI.begin();
  mfrc522.PCD_Init();
  Serial.println("RFID inicializado. Insira o cartão.");

  Serial.println("Setup finalizado. Loop iniciando...");
}

void loop() {
  // --- Leitura RFID (mesma lógica que o Ponto A) ---
  if (!mfrc522.PICC_IsNewCardPresent()) {
    // comport. igual ao Ponto A: indica para aproximar cartão
    // removi o delay longo pra manter responsividade (se quiser, volte ao delay(1000))
    yield();
  } else {
    if (!mfrc522.PICC_ReadCardSerial()) {
      Serial.println("Erro ao ler cartão");
      delay(1000);
    } else {
      Serial.println("\nNovo cartão detectado!");
      // monta UID do mesmo jeito que no Ponto A (String(..., HEX))
      String uidLido = "";
      for (byte i = 0; i < mfrc522.uid.size; i++) {
        uidLido += String(mfrc522.uid.uidByte[i], HEX);
      }
      Serial.print("UID lido: ");
      Serial.println(uidLido);

      String id_onibus;
      int linha;
      if (procurarOnibus(uidLido, id_onibus, linha)) {
        Serial.print("Ônibus reconhecido: "); Serial.print(id_onibus); 
        Serial.print(" Linha: "); Serial.println(linha);
        enviarComando(id_onibus, linha);
      } else {
        Serial.println("UID não reconhecido!");
      }

      mfrc522.PICC_HaltA();
      delay(1000); // pequeno debounce para o cartão
    }
  }

  // --- Processa MQTT ---
  if (client.connected()) client.loop();

  yield(); // essencial no ESP8266
}