#include "Arduino.h"
#include "Audio.h"
#include "SD_MMC.h"
#include "FS.h"
#include <Arduino_GFX_Library.h>
#include <LovyanGFX.hpp> 
#include "es8311.h"
#include "esp_check.h"
#include "Wire.h"
#include "frame2.h"
#include "NotoSansBold15.h"
#include <ESP32Time.h> 

ESP32Time rtc(0);
#define PA_CTRL 7
#define I2S_MCLK 8
#define I2S_BCLK 9
#define I2S_DOUT 12
#define I2S_LRC 10

#define I2C_SDA 42
#define I2C_SCL 41

#define EXAMPLE_SAMPLE_RATE (16000)
#define EXAMPLE_MCLK_MULTIPLE (256)  // If not using 24-bit data width, 256 should be enough
#define EXAMPLE_MCLK_FREQ_HZ (EXAMPLE_SAMPLE_RATE * EXAMPLE_MCLK_MULTIPLE)
#define EXAMPLE_VOICE_VOLUME (75)

LGFX_Sprite sprite; 
LGFX_Sprite sprite2; 

String curStation="";
String songPlaying="";
long bitrate=0;
bool connected=false;
int songposition=-220;
float voltage=4.20;
int batLevel=0;
int screFrame=0;

Audio audio;
int mode=0;
String modes[4]={"VOLUME","PLAY/STOP","NEXT","RANDOM"};
bool playing=1;
bool canDraw=0;
bool deb=0;
bool deb2=0;
int rssi=0;

int clk = 16;
int cmd = 15;
int d0 = 17;
int d1 = 18;
int d2 = 13;
int d3 = 14;

int chosen=0; //current song
int volume=2;
String letters[3]={"P","N","R"};
bool screensaverEnable=0;
unsigned long saverTime = 0;
int saverPeriod=12000;   // after 12 seconds screen saver will turn on
unsigned short grays[18];
unsigned short gray;
unsigned short light;
unsigned short volumeCol[5]={TFT_GREEN,TFT_YELLOW,TFT_ORANGE,TFT_RED,0xF81F};
int g[14]={0};  //graph

#define MAX_FILES 100

// Array to store file names
String audioFiles[MAX_FILES];
int fileCount = 0;

#define GFX_BL 46
Arduino_DataBus* bus = new Arduino_ESP32SPI(45 /* DC */, 21 /* CS */, 38 /* SCK */, 39 /* MOSI */, -1 /* MISO */);
Arduino_GFX* gfx = new Arduino_ST7789(
bus, 40 /* RST */, 0 /* rotation */, true, 240, 240);                

static esp_err_t es8311_codec_init(void) {

  es8311_handle_t es_handle = es8311_create(I2C_NUM_0, ES8311_ADDRRES_0);
  ESP_RETURN_ON_FALSE(es_handle, ESP_FAIL, TAG, "es8311 create failed");
  const es8311_clock_config_t es_clk = {
    .mclk_inverted = false,
    .sclk_inverted = false,
    .mclk_from_mclk_pin = true,
    .mclk_frequency = EXAMPLE_MCLK_FREQ_HZ,
    .sample_frequency = EXAMPLE_SAMPLE_RATE
  };

  ESP_ERROR_CHECK(es8311_init(es_handle, &es_clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16));
  ESP_RETURN_ON_ERROR(es8311_sample_frequency_config(es_handle, EXAMPLE_SAMPLE_RATE * EXAMPLE_MCLK_MULTIPLE, EXAMPLE_SAMPLE_RATE), TAG, "set es8311 sample frequency failed");
  ESP_RETURN_ON_ERROR(es8311_voice_volume_set(es_handle, EXAMPLE_VOICE_VOLUME, NULL), TAG, "set es8311 volume failed");
  ESP_RETURN_ON_ERROR(es8311_microphone_config(es_handle, false), TAG, "set es8311 microphone failed");

  return ESP_OK;
}

void listFiles(fs::FS &fs, const char *dirname, uint8_t levels) {
    Serial.printf("Listing directory: %s\n", dirname);

    File root = fs.open(dirname);
    if (!root) {
        Serial.println("Failed to open directory");
        return;
    }
    if (!root.isDirectory()) {
        Serial.println("Not a directory");
        return;
    }

    File file = root.openNextFile();
    while (file && fileCount < MAX_FILES) {
        if (file.isDirectory()) {
            Serial.print("DIR : ");
            Serial.println(file.name());
            if (levels) {
                listFiles(fs, file.name(), levels - 1);
            }
        } else {
            String filename = file.name();
            filename.toLowerCase();
            if (filename.endsWith(".mp3")) {
                Serial.print("FILE: ");
                Serial.println(file.name());
                audioFiles[fileCount] = "/" + String(file.name());
                fileCount++;
            }
        }
        file = root.openNextFile();
    }
    
    Serial.printf("Found %d MP3 files\n", fileCount);
}

void resetClock()
{
   rtc.setTime(0, 0, 0, 17, 1, 2021);
}

void setup() {

  Serial.begin(115200);
  Wire.begin(I2C_SDA, I2C_SCL);
  gpio_hold_dis((gpio_num_t)2);
  pinMode(0, INPUT_PULLUP); // left na GPIO0
  pinMode(5, INPUT_PULLUP); // mid button
  pinMode(4, INPUT_PULLUP); // right button

  // batt enable
  pinMode(2,OUTPUT);
  digitalWrite(2,HIGH);

  resetClock();

  pinMode(PA_CTRL, OUTPUT);
  digitalWrite(PA_CTRL, HIGH);
  es8311_codec_init();

  gfx->begin();
  gfx->fillScreen(RGB565_BLACK);
  analogWrite(GFX_BL,90); 

   if (!SD_MMC.setPins(clk, cmd, d0, d1, d2, d3)) {
    Serial.println("Pin change failed!");
    gfx->setCursor(2, 20);
  gfx->setTextSize(2);
  gfx->setTextColor(RGB565_GREEN);
  gfx->println("SD card Pin change failed!");
    return;
  }
  if (!SD_MMC.begin()) {
    Serial.println("Card Mount Failed");
     gfx->setCursor(2, 20);
  gfx->setTextSize(2);
  gfx->setTextColor(RGB565_GREEN);
  gfx->println("Card Mount Failed");
    return;
  }


  gpio_hold_en((gpio_num_t)2);

    //SCREEN BRIGHTNESS 0-255

  sprite.setColorDepth(16);     // RGB565
  sprite.createSprite(240, 240); 
  sprite2.createSprite(230, 16); 
  sprite.setSwapBytes(true);
  sprite2.setSwapBytes(true);
  sprite.loadFont(NotoSansBold15);

     int co = 214;
    for (int i = 0; i < 18; i++) {
    grays[i] = sprite.color565(co, co, co+40);
    co = co - 13;
    Serial.print("grays[");
    Serial.print(i);
    Serial.print("] = 0x");
    Serial.println(grays[i], HEX);
    }

  sprite2.setTextColor(grays[0],TFT_BLACK);

   listFiles(SD_MMC, "/", MAX_FILES);



  audio.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT, I2S_MCLK);
  audio.setVolume(volume*4); // 0...21
  audio.connecttoFS(SD_MMC, audioFiles[0].c_str());
  songPlaying=audioFiles[0];
  resetClock();
}

void draw3()
{
     if(playing)
     songposition=songposition-2;
     if(songposition<-220) songposition=220;
     sprite2.fillSprite(TFT_BLACK);  
     sprite2.drawString(songPlaying,songposition,5);  

    uint16_t *buf2 = (uint16_t*)sprite2.getBuffer();
    int total2 = 230 * 16;
   for (int i = 0; i < total2; i++) {
    buf2[i] = __builtin_bswap16(buf2[i]);
   }
   gfx->draw16bitRGBBitmap(5, 213, buf2, 230, 16);
}


void draw2()
{

sprite.drawString("Hello",20,20,2);

if(screensaverEnable)
gray=0x0001;
else
gray=grays[16];

        light=grays[12];
        sprite.fillRect(0,0,240,240,gray);
        
        //stations frame
        sprite.fillRect(4,20,150,172,BLACK);
        sprite.drawRect(4,20,150,172,light);

        // time and grapg frame
        sprite.fillRect(160,20,74,60,BLACK);
        sprite.drawRect(160,20,74,60,light);
        sprite.fillRect(174,24,4,10,TFT_RED);
        sprite.fillRect(174,37,4,10,TFT_GREEN);
       

        //battery
          sprite.fillRect(200,117,35,19,BLACK);
           sprite.drawRect(200,117,35,19,grays[13]);
          sprite.drawRect(207,121,17,10,TFT_GREEN);
          sprite.fillRect(209,123,batLevel,6,TFT_GREEN); //bat lvl
          sprite.fillRect(224,124,2,4,TFT_GREEN);

        //screensaver
        sprite.fillRect(160,185,74,9,BLACK);
        sprite.drawRect(160,185,74,9,light);
        if(!screensaverEnable){
        int len=map((saverTime+saverPeriod)-millis(),0,12000,0,68);
        sprite.fillRect(163,188,len,3,0x45BA);
        }

           //volume bar
        sprite.fillRoundRect(160,144,74,3,2,volumeCol[volume-1]);
        sprite.fillRoundRect(146+(volume*15),141,14,8,2,grays[2]);
        sprite.fillRoundRect(149+(volume*15),143,8,4,2,grays[10]);

         //songplaying frame
        sprite.fillRect(4,212,232,18,BLACK);
        sprite.drawRect(4,212,232,18,light);

        sprite.fillRect(149,20,5,172,grays[11]);

        int sliderPos = map(chosen, 0, fileCount, 12, 162);

        //sprite.pushImage(160,85,75,30,WINAMP);

        
        sprite.fillRect(149,sliderPos+8,5,20,grays[2]);
        sprite.fillRect(151,sliderPos+12,1,12,grays[16]);

        sprite.fillRect(4,6,150,3,ORANGE);
        sprite.fillRect(4,11,150,3,grays[10]);
        sprite.fillRect(190,6,45,3,ORANGE);
        //sprite.fillRect(160,194,74,1,ORANGE);
        sprite.fillRect(190,11,45,3,grays[10]);
        
       

        //frame top and bot
        sprite.drawRect(0,0,239,239,light);
        sprite.fillRect(5,234,230,2,grays[13]);
        

       sprite.setTextColor(grays[1],gray);
       sprite.drawString(" PLAYLIST ",42,2,2);
       sprite.drawString("MP3",160,2,2);

        //song list

       if(screensaverEnable)
       {
         sprite.pushImage(4,20,150,172,logo2[screFrame]); 
         sprite.drawRect(4,20,150,172,grays[10]);
       }
      else
       {
        if(chosen<5)
        for(int i=0;i<9;i++)
        {
        if(i==chosen) sprite.setTextColor(TFT_GREEN,TFT_BLACK); else  sprite.setTextColor(TFT_DARKGREEN,TFT_BLACK);
        sprite.drawString(audioFiles[i].substring(1,19),10,26+(i*18),2);
        }

        int yos = 0;
        if(chosen>=5)
           for(int i=chosen-5;i<chosen-5+9;i++)
        {
        if(i==chosen) sprite.setTextColor(TFT_GREEN,TFT_BLACK); else  sprite.setTextColor(TFT_DARKGREEN,TFT_BLACK);
        sprite.drawString(audioFiles[i].substring(1,19),10,26+(yos*18),2);
        yos++;
        }
       }

       
        sprite.setTextColor(grays[0],gray);
        sprite.drawString("ESPAMP",158,86); 
        sprite.setTextColor(TFT_RED,gray);
        sprite.drawString("MP3 PLAYER",160,102,1); 
      
        sprite.setTextColor(grays[6],gray);
        sprite.drawString("SONG PLAYING",6,200,1); 
        sprite.drawString("VOLUME",160,120,1);
        sprite.setTextColor(grays[10],TFT_BLACK); 
        sprite.drawString("P",165,24,1); 
        sprite.drawString("L",165,34,1); 
        sprite.drawString("A",165,44,1); 
        sprite.drawString("Y",165,54,1); 
        sprite.setTextColor(TFT_DARKGREEN,TFT_BLACK); 
        
         sprite.drawString(modes[mode],183,25,1); 
         sprite.setTextColor(TFT_GREEN,TFT_BLACK); 
          sprite.drawString(rtc.getTime().substring(3,8),183,37); 
         
         sprite.setTextColor(grays[11],gray); 
         sprite.drawString("VOLOS PROJECTS 2026",122,200,1); 

        //graph
        
        for(int i=0;i<12;i++){ 
        if(screFrame%2==0 && playing==1)   
        g[i]=random(1,5);
        for(int j=0;j<g[i];j++)
        sprite.fillRect(172+(i*5),71-j*4,4,3,grays[4]);
        }
   

        sprite.setTextColor(grays[16],grays[5]);
        //butons
        for(int i=0;i<3;i++)
        {
          sprite.fillRoundRect(160+(i*26),156,22,18,4,grays[5]);
          sprite.drawString(letters[i],166+(i*26),158); 
          sprite.fillRect(160+(i*26),178,22,3,grays[13]);
        }

        sprite.fillRect(160,132,35,3,grays[13]);

        if(mode==0)
        sprite.fillRect(160,132,35,3,TFT_ORANGE);
        if(mode==1)
        sprite.fillRect(160,178,22,3,TFT_ORANGE);
         if(mode==2)
        sprite.fillRect(186,178,22,3,TFT_ORANGE);
       if(mode==3)
        sprite.fillRect(212,178,22,3,TFT_ORANGE);

     if(playing)
     songposition=songposition-2;
     if(songposition<-220) songposition=220;
     sprite2.fillSprite(TFT_BLACK);  
     sprite2.drawString(songPlaying,songposition,5);  

       uint16_t *buf2 = (uint16_t*)sprite2.getBuffer();
    int total2 = 230 * 16;
   for (int i = 0; i < total2; i++) {
    buf2[i] = __builtin_bswap16(buf2[i]);
   }
     sprite.pushImage(5,213,230,16,buf2);
   

uint16_t *buf = (uint16_t*)sprite.getBuffer();
int total = 240 * 240;

for (int i = 0; i < total; i++) {
    buf[i] = __builtin_bswap16(buf[i]);
}

gfx->draw16bitRGBBitmap(0, 0, buf, 240, 240);

canDraw=0;
//draw3();
}






void measureBatt()
{
    uint16_t mv = analogReadMilliVolts(1);  // mV na ADC pinu
    float vbat = (mv / 1000.0) * 3.0;             // stvarni napon baterije

    voltage = vbat;
    char vol_buffer[8];
    sprintf(vol_buffer, "%.2f", voltage);

    // izračun postotka baterije (Li-ion)
    float minV = 3.0;
    float maxV = 4.2;

    float pct = (vbat - minV) / (maxV - minV);
    pct = constrain(pct, 0.0, 1.0);

    batLevel = pct * 13.0;
}


void resetScreenSaver()
{
   screensaverEnable=false;
   saverTime=millis();
}

void loop() {

  //measure signal strength
   static unsigned long lastRSSI = 0;
   static unsigned long lastSlide = 0;
   static unsigned long lastScreen = 0;
    
   if(!screensaverEnable)
   {
    if (millis() >saverTime+saverPeriod) 
    screensaverEnable=true;
   }



if (millis() - lastRSSI > 60) {   // every 240 ms
    lastRSSI = millis();
    measureBatt();
    screFrame++;
    if(screFrame>19) screFrame=0;
    canDraw=1;
}

/*
if (millis() - lastSlide > 30) {   // svakih 1 sekundu
    lastSlide = millis();
    draw3();
}*/


  if (digitalRead(5) == LOW) {
  if(deb==0)
      {
        resetScreenSaver();
        deb=1;
        mode++;
        if(mode>3) mode=0;
        canDraw=1;
      }
  }else deb=0;


    if (digitalRead(4) == LOW) {
  if(deb2==0)
      {
        resetScreenSaver();
        deb2=1;
        canDraw=1;
        if(mode==0){
        volume++;
        if(volume==6) volume=1;
        audio.setVolume(volume*4);
        }

         if(mode==1){
        playing=!playing;
     
      audio.pauseResume();
    
        }

           if(mode==2){
             chosen++;
            if(chosen==fileCount) chosen=0;
             audio.connecttoFS(SD_MMC, audioFiles[chosen].c_str());
            songPlaying=audioFiles[chosen];
            playing=1;
            resetClock();
           }

               if(mode==3){
             chosen=random(0,fileCount);
           
             audio.connecttoFS(SD_MMC, audioFiles[chosen].c_str());
            songPlaying=audioFiles[chosen];
            playing=1;
            resetClock();
           }
        
      }
  }else deb2=0;
  
    if (digitalRead(0) == LOW) {
    esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0); // probudi se kad gumb opet bude LOW
    digitalWrite(PA_CTRL, LOW);
    delay(200);
    esp_deep_sleep_start();
  }

  vTaskDelay(5);
  audio.loop();

   if(canDraw)
   draw2();

}

// optional
void audio_info(const char *info) {
  Serial.print("info        ");
  Serial.println(info);
}
void audio_id3data(const char *info) {  //id3 metadata
  Serial.print("id3data     ");
  Serial.println(info);
}


void audio_eof_mp3(const char *info) {
    resetClock();
    Serial.print("eof_mp3     ");
    Serial.println(info);
    if(mode==3)
    {chosen=random(0,fileCount);}
    else{
    chosen++; if(chosen==fileCount) chosen=0;
    }
    audio.connecttoFS(SD_MMC,audioFiles[chosen].c_str()); 
}



