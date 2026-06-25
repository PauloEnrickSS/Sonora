#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <EEPROM.h>
#include <SPI.h>
#include <MFRC522.h>

// Configurações WiFi
char ssid[] = "usuario;
char senha[] = "senha";

// Pinos RFID
#define SS_PIN 5
#define RST_PIN 4

MFRC522 mfrc522(SS_PIN, RST_PIN);

// MQTT
const char* mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;
const char* mqtt_topic = "onibus/ponto";

WiFiClient espClient;
PubSubClient client(espClient);

// Estrutura ônibus
struct Onibus {
  String uid;
  String id_onibus;
  int linha;
};

Onibus listaOnibus[] = {
  {"64272", "2723", 10},
  {"a254aa0", "2590", 20},
  {"424aa64", "1178", 30}
};

// Buscar ônibus pelo UID
bool procurarOnibus(String uidLido, String &id_onibus, int &linha) {
  uidLido.toLowerCase();

  for (int i = 0; i < sizeof(listaOnibus) / sizeof(listaOnibus[0]); i++) {
    if (listaOnibus[i].uid == uidLido) {
      id_onibus = listaOnibus[i].id_onibus;
      linha = listaOnibus[i].linha;
      return true;
    }
  }

  return false;
}

// Enviar comando MQTT
void enviarComando(String id_onibus, int linha) {
  StaticJsonDocument<200> doc;
  doc["acao"] = "onibus_passando";
  doc["id_onibus"] = id_onibus;
  doc["linha"] = linha;
  doc["ponto"] = "A";

  char buffer[256];
  size_t n = serializeJson(doc, buffer);

  bool enviado = client.publish(mqtt_topic, buffer, n);

  Serial.print("Comando enviado? ");
  Serial.println(enviado ? "SIM" : "NAO");
  Serial.print("Payload: ");
  Serial.println(buffer);
}

// Reconectar MQTT
void reconnectMQTT() {
  while (!client.connected()) {
    Serial.print("Tentando conectar ao MQTT...");

    if (client.connect("pontoA")) {
      Serial.println("Conectado!");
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

  Serial.println("\n=== Inicializando Ponto A ===");

  // Inicializa EEPROM
  EEPROM.begin(512);

  int contadorReinicios = EEPROM.read(0);
  contadorReinicios++;

  EEPROM.write(0, contadorReinicios);
  EEPROM.commit();

  Serial.print("Contador de reinicializações: ");
  Serial.println(contadorReinicios);

  // Inicializa SPI e RFID
  SPI.begin();
  mfrc522.PCD_Init();

  Serial.println("RFID iniciado! Aproxime o cartão...");

  // WiFi
  WiFi.begin(ssid, senha);
  Serial.print("Conectando WiFi...");

  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(500);
  }

  Serial.println("\nWiFi conectado!");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());

  // MQTT
  client.setServer(mqtt_server, mqtt_port);
}

void loop() {
  reconnectMQTT();
  client.loop();

  // Leitura RFID
  if (!mfrc522.PICC_IsNewCardPresent()) {
    Serial.println("Aproxime o cartão do leitor...");
    delay(1000);
    return;
  }

  if (!mfrc522.PICC_ReadCardSerial()) {
    Serial.println("Erro ao ler cartão");
    delay(1000);
    return;
  }

  String uidLido = "";

  for (byte i = 0; i < mfrc522.uid.size; i++) {
    uidLido += String(mfrc522.uid.uidByte[i], HEX);
  }

  Serial.print("UID lido: ");
  Serial.println(uidLido);

  String id_onibus;
  int linha;

  if (procurarOnibus(uidLido, id_onibus, linha)) {
    Serial.print("Ônibus reconhecido: ");
    Serial.print(id_onibus);
    Serial.print(" Linha: ");
    Serial.println(linha);

    enviarComando(id_onibus, linha);
  } else {
    Serial.println("UID não reconhecido!");
  }

  mfrc522.PICC_HaltA();
  delay(10000);
}