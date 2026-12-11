Проверка чтения кода лобби на скриншоте (Linux, без Windows).
ocr_test.cpp собран из функций src/friends/detect.inc (глифы, segmentText, ocrCode, grabCorner, compassVisible) с заглушкой grabPart.
Вход: .raw = int32 ширина, int32 высота, затем BGRA. Пример: python3 - скрипт в истории чата 11.12; ожидается p5043-n74dc-xhmls.
При изменении detect.inc пересобрать файл тем же способом.
