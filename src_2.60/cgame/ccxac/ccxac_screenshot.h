#ifndef CCXAC_SCREENSHOT_H
#define CCXAC_SCREENSHOT_H

namespace ccxac {

/* Capture et compression JPEG côté client. */
class Screenshot {
public:
    /* Compresse un tampon RGB/RGBA en JPEG ; l'appelant libère le résultat. */
    static unsigned char* compressRawToJpeg(const unsigned char* rawData, int width, int height,
                                             int channels, int quality, int* outSize);
};

} /* namespace ccxac */

#endif /* CCXAC_SCREENSHOT_H */
