---
title: Text in images
nav_order: 10
---

# Text in images

Morello reads the text in your images, such as screenshots, scans and photos, so that search can find it. This is called OCR (optical character recognition). It runs on your computer, and your images are not sent anywhere.

This example shows all the text found in one image, with a box around each piece:

![An invoice, with a red box around each piece of text found in it](images/ocr-detections.png)

The boxes appear when you press **Highlight Text** in the **Image** tab. When you search, only the text that matches is highlighted.

## Search

1. Type the words to find in the [search](search.md) field.
2. Press `Enter`.

Matches in images are marked **Text in Images** in the results. Click one to go to the image, where the matching text is highlighted. To search without the images, clear **Text in Images** in **Filters**.

![A search result found in the image of an invoice](images/image-match.png)

## When images are read

Images are read in the background when you insert them and when you open a document. Reading a document with many images for the first time can take a while. The status bar shows the progress. You can keep working, and the result is saved with the document.

You can also read them again:

| To read | Use |
|:--|:--|
| All images | **File > Tools > Scan Text in All Images** |
| One image | Right-click it and choose **Scan Text in Image**, or press **Scan Text** in the **Image** tab |

## Check the result

Click an image and open the **Image** tab. **Highlight Text** marks the text that was found, and **Scan Text** reads the image again.

To see how many images of a node have been read, open its properties with `F2`.

Small, blurred or handwritten text may be missed or read wrongly.

## If the menu items are missing

If you build the program from source, turn this feature on with the CMake option `-DUSE_NCNN=ON`.
