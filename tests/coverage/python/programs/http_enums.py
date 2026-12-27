# Covers: stdlib.http
import http
from http import HTTPMethod, HTTPStatus

print(http.HTTPMethod is HTTPMethod, http.HTTPStatus is HTTPStatus)
for status in HTTPStatus:
    print(status.name, int(status), status.phrase, status.description,
          status.is_informational, status.is_success, status.is_redirection,
          status.is_client_error, status.is_server_error)
    print(str(status), repr(status), status == status.value, HTTPStatus(status.value) is status)
for label, status in HTTPStatus.__members__.items():
    if label != status.name:
        print(label, status.name, HTTPStatus[label] is HTTPStatus(status.value))
for method in HTTPMethod:
    print(method.name, str(method), repr(method), method.description,
          method == method.value, method.lower(), HTTPMethod(method.value) is method)
for cls, value in ((HTTPStatus, 0), (HTTPStatus, 600), (HTTPMethod, 'get'), (HTTPMethod, 'FETCH')):
    try:
        print(cls(value))
    except ValueError as exc:
        print(str(exc))
