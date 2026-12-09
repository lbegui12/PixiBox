#pragma once
// Inclus de force (-include) dans chaque fichier compilé, voir platformio.ini.
// wolfSSL passe en mode ESP-IDF quand PLATFORMIO et ESP_PLATFORM sont définis,
// ce qui est incompatible avec ARDUINO ("Found both ESPIDF and ARDUINO").
// Rien d'autre dans le projet n'utilise PLATFORMIO.
#undef PLATFORMIO
