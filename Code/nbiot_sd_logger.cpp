#include <Arduino.h>
#include <SoftwareSerial.h>
#include <SPI.h>
#include <SD.h>
#include <ctype.h>
#include <string.h>

// ========================================
// NB-IoT 2 Click - UART
// ========================================
// RX = PA3 (verbonden met TX van de Click)
// TX = PA2 (verbonden met RX van de Click)
SoftwareSerial SerialNB(PA3, PA2);

const uint32_t MODEM_BAUD = 9600;

// ========================================
// SD-kaart - Nucleo-F401RE
// ========================================
// CS   = D10 / PC4
// MOSI = D11 / PA7
// MISO = D12 / PA6
// SCK  = D13 / PA5
const uint32_t SD_CS = PC4;

bool sdReady = false;

// ========================================
// Buffers voor AT-commando's en berichten
// ========================================
const size_t CMD_SIZE = 256;
const size_t MSG_SIZE = 220;
const size_t MODEM_LINE_SIZE = 128;

char commandBuffer[CMD_SIZE];
size_t commandLength = 0;

char modemLine[MODEM_LINE_SIZE];
size_t modemLineLength = 0;

char pendingMessage[MSG_SIZE];
bool pendingMessageValid = false;

bool previousWasCR = false;


// ========================================
// Controleer of het commando AT+QISEND is
// ========================================
bool isQISEND(const char* cmd)
{
    const char prefix[] = "AT+QISEND=";

    for (size_t i = 0; i < sizeof(prefix) - 1; i++)
    {
        if (toupper((unsigned char)cmd[i]) != prefix[i])
        {
            return false;
        }

        if (cmd[i] == '\0')
        {
            return false;
        }
    }

    return true;
}


// ========================================
// Haal het bericht uit AT+QISEND
// Voorbeeld: AT+QISEND=0,5,"Hallo"
// Resultaat: Hallo
// ========================================
bool extractMessage(const char* cmd,
                    char* output,
                    size_t outputSize)
{
    const char* equals = strchr(cmd, '=');

    if (equals == nullptr)
        return false;

    const char* comma1 = strchr(equals + 1, ',');

    if (comma1 == nullptr)
        return false;

    const char* comma2 = strchr(comma1 + 1, ',');

    if (comma2 == nullptr)
        return false;

    const char* start = comma2 + 1;

    while (*start == ' ')
        start++;

    const char* end;

    if (*start == '"')
    {
        start++;
        end = strrchr(start, '"');

        if (end == nullptr)
            return false;
    }
    else
    {
        end = start + strlen(start);
    }

    size_t len = end - start;

    if (len == 0 || len >= outputSize)
        return false;

    memcpy(output, start, len);
    output[len] = '\0';

    return true;
}


// ========================================
// Sla een succesvol verstuurd bericht op
// ========================================
void saveMessageToSD(const char* message)
{
    if (!sdReady)
    {
        Serial.println(
            "\r\n[SD] FOUT: SD-kaart niet beschikbaar."
        );
        return;
    }

    File file = SD.open("/messages.txt", FILE_WRITE);

    if (!file)
    {
        Serial.println(
            "\r\n[SD] FOUT: messages.txt openen mislukt."
        );
        return;
    }

    // millis() is de verstreken tijd sinds het opstarten
    file.print("Tijd sinds start: ");
    file.print(millis());
    file.print(" ms | Bericht: ");
    file.println(message);

    file.close();

    Serial.println(
        "\r\n[SD] Bericht opgeslagen in /messages.txt"
    );
}


// ========================================
// Verwerk een volledige antwoordregel
// van de NB-IoT-modem
// ========================================
void processModemLine()
{
    if (modemLineLength == 0)
        return;

    modemLine[modemLineLength] = '\0';

    if (pendingMessageValid)
    {
        if (strstr(modemLine, "SEND OK") != nullptr)
        {
            // De modem meldt dat het versturen gelukt is
            saveMessageToSD(pendingMessage);
            pendingMessageValid = false;
        }
        else if (strstr(modemLine, "SEND FAIL") != nullptr ||
                 strstr(modemLine, "ERROR") != nullptr)
        {
            Serial.println(
                "\r\n[NB-IoT] Verzendfout: "
                "bericht niet als succesvol opgeslagen."
            );

            pendingMessageValid = false;
        }
    }

    modemLineLength = 0;
}


// ========================================
// Stuur het ingevoerde AT-commando door
// ========================================
void sendCommandLine()
{
    if (commandLength == 0)
        return;

    commandBuffer[commandLength] = '\0';

    Serial.print("\r\n[TX] ");
    Serial.println(commandBuffer);

    if (isQISEND(commandBuffer))
    {
        char message[MSG_SIZE];

        // Een nieuw QISEND-commando wordt verwerkt
        pendingMessageValid = false;

        if (extractMessage(commandBuffer,
                           message,
                           sizeof(message)))
        {
            strncpy(pendingMessage, message,
                    sizeof(pendingMessage) - 1);

            pendingMessage[sizeof(pendingMessage) - 1] = '\0';
            pendingMessageValid = true;

            Serial.println(
                "[INFO] Bericht herkend; wachten op SEND OK."
            );
        }
        else
        {
            Serial.println(
                "[WAARSCHUWING] Bericht uit QISEND "
                "kon niet worden gelezen."
            );
        }
    }

    // Verstuur het volledige AT-commando naar de modem
    SerialNB.print(commandBuffer);
    SerialNB.write('\r');

    commandLength = 0;
}


// ========================================
// Setup
// ========================================
void setup()
{
    Serial.begin(9600);
    SerialNB.begin(MODEM_BAUD);

    delay(2000);

    Serial.println();
    Serial.println("====================================");
    Serial.println(" NB-IoT 2 Click + SD-kaart");
    Serial.println("====================================");

    // SD-kaart initialiseren
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);

    SPI.setMOSI(PA7);
    SPI.setMISO(PA6);
    SPI.setSCLK(PA5);
    SPI.begin();

    delay(100);

    Serial.println("SD-kaart initialiseren...");

    if (SD.begin(SD_CS))
    {
        sdReady = true;
        Serial.println("SD-kaart OK.");
        Serial.println("Logbestand: /messages.txt");
    }
    else
    {
        sdReady = false;
        Serial.println("FOUT: SD-kaart niet gevonden.");
        Serial.println("Controleer de bedrading en FAT32.");
    }

    Serial.println();
    Serial.println("Typ een AT-commando en druk op Enter.");
    Serial.println("Voorbeeld: AT");
}


// ========================================
// Hoofdprogramma
// ========================================
void loop()
{
    // ------------------------------------
    // 1. Lees een commando van de pc
    // ------------------------------------
    while (Serial.available() > 0)
    {
        char c = Serial.read();

        if (c == '\r' || c == '\n')
        {
            // Voorkom dubbel verwerken bij CR + LF
            if (c == '\n' && previousWasCR)
            {
                previousWasCR = false;
                continue;
            }

            previousWasCR = (c == '\r');

            sendCommandLine();
        }
        else
        {
            previousWasCR = false;

            if (commandLength < sizeof(commandBuffer) - 1)
            {
                commandBuffer[commandLength++] = c;
            }
            else
            {
                commandLength = 0;

                Serial.println(
                    "\r\n[FOUT] AT-commando te lang."
                );
            }
        }
    }

    // ------------------------------------
    // 2. Lees de antwoorden van de modem
    // ------------------------------------
    while (SerialNB.available() > 0)
    {
        char c = SerialNB.read();

        // Toon de ontvangen data op de pc
        Serial.write(c);

        // Bouw de modemrespons regel voor regel op
        if (c == '\r' || c == '\n')
        {
            processModemLine();
        }
        else if (modemLineLength < sizeof(modemLine) - 1)
        {
            modemLine[modemLineLength++] = c;
        }
        else
        {
            // Regel te lang: buffer opnieuw beginnen
            modemLineLength = 0;
        }
    }
}
