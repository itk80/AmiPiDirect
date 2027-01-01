FROM tobix/pywine:3.11
COPY wheels/ /wheels/
RUN wine python -m pip install --no-index --find-links Z:\\wheels pyinstaller==6.22.3 setuptools==80.10.2 pyfatfs==1.1.0 amitools==0.10.0 && wine python -m pip check
