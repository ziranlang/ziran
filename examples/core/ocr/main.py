import binding as ocr

result = ocr.recognize(-1)
print(result.state)
print(result.reason)
