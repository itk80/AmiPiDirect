# SPDX-License-Identifier: MPL-2.0
"""OS4 DiskObjects from owner-supplied 64x64 icon artwork.
The table contains zlib-compressed RGBA samples. Source PNG hashes refer
to the originals before macOS sips -Z 64 conversion. No OS icon assets.
"""
import base64
import struct
import zlib

ART = {
    # c1859c832cf1a91e8df1b425c1eeedace56a01a6c73cae0fe96a8828faab7f1e
    "PiMon": (
        b"eNrtWnlwm+WZD7TstrCd7UWB3Ilz2JYs675v2brvy5IsWdZhyfIl37djOb7ixLFjJ7ZzhyM0kJCSAwiBEO5rKbAcCy1HKVBK"
        b"291uodPubinNbx+ZdvbfnZLQ0Mk7885nZSxLv+d9nt/x5Vuy5Mq6sq6sK+vKurKurCvr4i29w7HCG8+YKqprA1anT7iazf7m"
        b"3zPelSUl37IHq43RuraJZEvfk5nO3EdNfSPI0q5t67+QbO5+ryrTfNJXXdNabvfw6S1f+3vB3t7VZ9u5sPvdXXv2Y8/NhzEx"
        b"uxs9w1vR0jeMpp7NaO4fRdvgFrTlJhZ/TjV3fxrNZF8LRJMLFrfPLhQKv/Nlxa5Wq786NrH1xUgsiXKDGRXBMNq7ujE5NY25"
        b"3XsxM78Xo5M70UXYs91DqO8YQF17H+pae1Gb7UQs3YhgVfwDhzd4uMxidzMkkm9/mfA3NjYu7+7t/y1HIEYRm4ubCtZjxcZC"
        b"rGeVQqLVojIeQ+/gIKZmdmLH7DxyY9vQ0NZDuBsQiacRjtWgsjqJUFUCvkAYNof7PYPJNi9Xq+X056+63PH3DAzIGptbUVjK"
        b"xgYBH0PT0+gYGUa8tQWGgB9srQobJXxwtDLYgl5kO9owtmUrxie2ob2zBxHC7vYH4fIE4HT74XB66eqD0+O/4KsIPWixWNZe"
        b"zvj7Nm2KJGozWFtaArXTgX1HjmB8fg4zhw6hjeqQ7OxAsD4DfdCPUp0K60QcsBQSOPw+tHZ0YnR8C/oHBhGJxuD2+pFIptDR"
        b"3YP+TYPItrbBaLHfTx/zlcsVfy99UX9VFVayGEi2tWJw+yTq+nqRyfUh2tWCUGM9/HUpeFJJOBMxGENBiEwGrBPysIZVArFS"
        b"hapYnOowjh0zs5jYtg3ZllY43B4oteWQaQy/EwiUKy5b7u/sOmir8GE1twQJ6vl0VweqW5rRevM4GvcOwZmM0a6GuSoEtdcJ"
        b"gUkPtk4DTpkWRTIplhcXE19shNnuwOBgDuV6E4QSOYRyNeTlVmht/j9I1PrCy5b/mlrOaF0WrBPz4IhFYY1G4CC8LSe2ILG7"
        b"B/qwH1KPFQy9AmsVfKyQsLGS9jI2EyvYLKygubmB8Es1WmTq6iEQy1HKF4EtkEKqM0FH+IvYovWXKfyrMnUNP5Q6y7BBKoDC"
        b"boPSaYc+GUD6ZA7m4WoUaIVYqeEu7hVKDphhLcyzCSzjM7GslIGbmEW4oXAjRCoNajMZ8IRiKFSkG+EqeP3Eib7ABV849rSr"
        b"IrLJaHVJli5deu1fPpzHkxYYrU61zReUKwyGm75o8Dye7dp4Kv22wKlCiUsFRaUDxq4ILMPU8wczEHfYsUzBwqpyHlbp6ew1"
        b"HMgGfXAdacRyaQmWcvL4i3FjUSHEWh1StbXg0NlbbE6Mjo1ix44pzMwSJ0xOoy83imRdFnZv8A2XP3gg09R6tqWr/3ed/Tl0"
        b"DWxGqj77H1aH+1YeT/KFzYrNFvxuOFr9S7ZBhlKvBuaRath2JeE4nIF81AtRpw2FldT3DtFn+PVclO+qgn6+GivkLCz7C35G"
        b"MeR6PZKpFEq5fNgdTmwaGScfOY+tWycwMzP92aZa3HHsOB578ik8/+JLeP3Nt/Hiq69jdn4fwqSjVrsL2nLDr4RSheWLwO9w"
        b"BFb4gpW/ZSlF2CASolguRYFBCMv+BLhZA8SDLniPZyHssYPTQLzWZUf57ig024NYLmNhKbsYN5XkNwMaqwWxRBKlbOIRpwt7"
        b"D9+J204/hNzQELZObCFt2IFT996LzcNjaCZNzfQ0or61AXOktY8+/hQmp2fhrQjBQjVwegMf6/UW3qXG7/GE1ru8/v9migVY"
        b"xyc943GwjMfEai0XzJgGuvkIFNsqoN4egp16wnMyS6/9UIx4UWAXYY2Otzj/S0uZKCfeCEeqwCrlkA/w4ubjp3HwxP3o6u7G"
        b"BOH/wcmT5BFjGJnbglOPnsbOu+YwvTCOKapxT2cNTp95ELccOYb65nZ09Q8iUVv3GH3Fay5t/3sYNqf7kxKBAKtZxOW0l7EZ"
        b"WMploDiigvvuBjBqNFhRzsFKOw/222rBazNDOuiGZjIALdVlmZB4kMOExe9GwO8Hi3yzP1SJ4/sO4iD1de9AP+b37EG6vhEN"
        b"Pc244+wxOusp9Pb1k3eMwx9wY6ifPHZbAo889S84duI0Wjp7EU/XQ6HRqC4lfqvVVWqxOT5l8QRYxSgBZWAspX7O93Uef8U9"
        b"LVhtyfMeaZ6WgzVWweLWTocgH/eC3WCAcoQwJ3VwRYPw2OxgE/5IPIH7Mylsr0mhvbeX5nsBMqMGjbPNGNiUQ11TE9w+P/Tk"
        b"Gez0nm6jFuNJIWbmZnH2/GOI1tTCSj5aplSPX0r8JpOdYzRbL3CJs1cXUd9TBlhGXHYTqxjrTELifxuWEc8vl5cS35Uucv5K"
        b"HQfmW5MQdFpxfeE6LBexsFYngL+qEtYyPTjU/wnCfa4mjmHC0dbVhdGJrVC4tAi2R0gTgzTjjkW/1Opx4mZLGRwCITLVfvQ2"
        b"ZbDv1tsRiiYgkirB4ghPXEr8Uql2FWnVf2WoN8PkYVczSxZnIO9rFrmdW4xlAupvYQmWiUoWe325shS+k83Y6JeR7m/AKj4b"
        b"BXwuApWV0MuV4HF5SOfxR8MYqGtEE3nJweERyNxq2Gs8UKnLodMbF2dkxFAGJ82egLyDWybDqMWALTvnYHf5wGLzweIKz1xi"
        b"CrzaYLbf0kI5ppvmsTpZQ5lXt+jpltJMr+CzsJxHuLnMRU5Y3AIGxC1W8oH5OjGxXk7aQdwZIvxKvgB8OstsTRqnXU400wzX"
        b"NdRh89g4hDY5pGkVJBIl5GoNVPQ5TNIKsUIFgUQKi1aDfuqHoa3bYXL6wJepyUPrDlxqDbiBxbpOpFD1WFyen6bqGtDZ24fa"
        b"bBPUdgvWCNiEmXqerquExAGCUtqEm2qyWsSmzUGxWgYGYa4IBMBhssAXy3BnZxuetRvREYmitr4OfZQLnJQfjZVWSKlHBGIJ"
        b"+ML8Fi/+XEKewS8Ro8XtxuDEdrgq41BaPBCpjeFLjR9A/h7F1UUsPpMrUWzTmq1vRynDdlN+7d7Ui2TCAZlejjWEfxVhLpDx"
        b"sUFFZ64Sg6VXo7RMDZ5EBrfHgw0biqBQ6zBL+n9cJkaO+inPBbWUC4ZGx8DmCcEkfmRzeOAQ5vwuZXMhlikwolWiuboaveNT"
        b"sIaSUFp9b/J4vH++lNhzudzVJpPpHwVq9Y0MgZq9kSsxLi/kpoq5ogM+n+lnPVnfH7f2hbBjKIaWtnq4wyFI9WVgyMUopM2g"
        b"s1/LYUNTboDRTP2ybiN0unIkqqrRUVuHdLoW1bEYIlVRtHf3oLOndxFvUREDJSWlKGGxFzfxPOKRCHLjWxDLdkNpq/i9SGvS"
        b"fxH5x+fz/QNPbfvuap66sESsMgW8Zf2bW4x3bu8y3N+Vkr+cDok/Sfh4CAQcpOH16OjpRratDQnCFkun0dDcspj15UoV1q7f"
        b"SPnXiHgiQV4wgVA4ghB5ovz2B0LopznYsnUbrDYHGIR/I2mOmOYhr5djU1NIkfcR68y/LpVqvwjs/7d8R7+yfybBPDTi6D6w"
        b"2bJnbsB4dDirfrg1Kv4g5uJd8FuI10QMcCUlxNUymN1OVMVjaOvsxOiWLeRbK8AU0FwwmHCR95vYNoH2jg7S+AqQv0aQsmBF"
        b"MASXx0u+rhYL+/Zh99592Lp9CtM7d2J6bhcqYwmU8EQoZnEf+iKhv3W2/Xvn9lVWnJv3DJ2aNI7fnNPvyWVU/1oflPwh7pXB"
        b"pJWgqLAYq0gPbpCRPgpZKOGXYp2YixKFBFK1GnyFDOtIO7nEZ56KAJraWqC3WGClHOR0e+GrCMJOnKAjf+Dx+aA3mRf9T97/"
        b"2akmEtIACXGAQKqGQKE5/JfZvJT3T99/Kvftxw+Fjed2V2w6MWkev3PcOLW1WfVwQ0j8UW1QCZ9Ni1LiqlWFRVip5GK5Uwa+"
        b"z4T1VI+1Gj5WKni4nrRwBenDBvIAApl0sRZlRjNUhDOvcRbydrpyI1KpNCI0Azy+EDLqdy9ht1jtUGvLYKRaOKk2NoebMqSN"
        b"crRhMo+bl0pdQ7P5lT/X4aKtd+5u/uYz30+Wn98X6r1/h2X09LR1YqpNc09zVPaLOsq6fjvpMY+HgqJirFWLsDKgxpoaNdZn"
        b"TJDUe8GM6FHq0IElEqGQdH+llEOawIGcNMFkLkOZqRwylRoK8jRaqoOE8OZfy4njVq5dDw7VwOPJ3yP2EGdayQ/p4KN6WF1e"
        b"KM1u0jx9+3KJ5Ot6vf46BnFTvgYXow/+/YnObzx9OCE7t+DtPLvTte2BeefYngH9XZ1xxftNVSpEPBpIxEJsKC5BgZw8v0uB"
        b"VSkd2N0mcCn3ygdDkA0GoI46oC8zosxgglKjhVAkxlqVAAVSLjhyLsrK1Yu411OeWMtiQm00oL2nb/EeiJHmIY9fqdaijHgy"
        b"3wMM4n+L1QYLeT6V1QeOWtd2/RL1P8lk9m/wbLZr8/8/czF64JH9Qdu5ed/2h/Z4J28ZsX2/P61+qzmqQk1AA7VSQt+DzlFI"
        b"263A2gYjOAM2KDd7IR8KQzZWDfNMDYzbU/CPZhCtq6bvbCEM5TAH7CittqJYJwdXpyY/JMVqqsVGhQiJ1ixOnDmLU2fO4Qd3"
        b"n8Cxo0cxOTmJIHlfvkgCJvmAdcUM6hsL1YY+y2CFIGb9jTLrWlhp0zB4S3jXkAe45mLgf+pQ0HjLsPXYcJP+ja6aMtSHdTCV"
        b"ycmPsLGGzqnApsCaOjOYnWbIN3sQ3hVHuLcK9ngYns4oYgsZ+Pc3wjCbgHmyBtKsH4JGN0y9ccjjlAVTFlRWGrHWo0Jh0IBj"
        b"95zET999F8+/9DLOPnge950+jdMnjtP1bpy55xRmZnbATPwgoDrk+0BJvsLuVqG7XoeBVgOat1T+orTVa/1z73+u/l9q412b"
        b"jjru7k5bLrTEDHCb8jPOxxoGA+utcmyoNaKg0QDxCHH1XBSRXASVyRBCIdJv0q4gXSOJMOKbKa8vpGDYlYB2JgrlVBim7Qlw"
        b"W31gNDthb6YZ7oqA3+hFZ38n7jx+FK+8+iqef+EFPP7oI3jkwbN4+Ox9eOLhh/Dcs89g38EDYJN2MEQC3Ei6Ig3p0Npk+N1A"
        b"j/M3nfvTkG7yT37efGM62Oh1Heh4XmRUwaSWQCERYg1x2wa9FGvieqzOGsHeZEf5VAjesRD8CR/xEel2RQgVlWEEyMME6Jp/"
        b"7aV/r0wGYBsJE/YoJNuroOzxo8xOXOAoh31zHfbdcxfG98/R70XgCnoo/7bhyB3fx7PPPo0Xn38Ozz/3LE6dOonmlhakmxpw"
        b"Q5kQ/0y5+nodD8uDOkiHItAOB1BSU/6rkgqt6a8FLppJrx860XfuyN1tuP2uDljaXFijFqJQI4E44sSGRitKcqQ3wz5IhkPw"
        b"7EygPOOFSq6GjfTIS3nGS1ruq/jsmt9m4imNkrJbxgf2OJ3ztgjKBqhfElHM7tyFl195Fa//+E28/NqPcPb8eeRGh0nnPXC4"
        b"7Ojr68bdd/8AA+QBucSBxXQG2d4O6LMVUKadWJWxgNXpALvO8KdCl/xMiUxm8kl8X/+r723sbey6/YfTOHsw9fHZQzUftR6q"
        b"w41tDpR2B2FqDEPU54N8OoTymSoYdsZhWKhBbEcDUk015E+t0BtNcHt9n93DJw+jNxhJpx2INlTBRzyooPeJJkNQjlfhzlPH"
        b"8eGHH+An77yNf3v9NTz3/PN48umnccfRO7H/0EF0kE90OKzo6GjHqtUFWLpsJWUAJurbWxDty0BWT9izJhQHFK9tUEnrRCLT"
        b"8pw699XP0/iqFodLPxH+Y8OxLqTuGkLPnj6kt9fQmVegLEpzXl2J5GwHrLszMO9OwLk3Dc/BOsQOZlE73IBwLAwz8bKe/IvN"
        b"ZkNlIoSaiXq4FpKQbg+hek8XWg6NQ52LwpWuRP/oEJ548gm88spLOHPfvbjr+F14iHqgi7QvFk/CQ764l7LD6tXrsHJlATwu"
        b"FTpzCXC6PSiOaT5er5fOc0U6Voq356Lc89Sz9NcVl0kbmYmyN3RTMfjGouif7YNmOg1bIojqqipUhSuRm6S6HOqBcXcapt10"
        b"9vvSsO7NoGYf5ZpsJW5ScRHoi6Nydx3UM2F4d9fj4ANH8Pabb+D9d97BvefPomOkH+5q4gXKBWNjo3j44fPYsWMGwcqqxbzn"
        b"9ZLfcznQSzOg1srBYnIQSlZAFTdjnU18nqlUuuXy0LcojV9Uv1u9uvprHKGaX2SVLXAaTR+V7YxBv9AEZ3scC7vGMLCpEy7y"
        b"YfX1aQzsHoJ7Tws0czX0O7WwEv9KphJgj1VBszMJ054ENh+bxY9+/Bp+/eHP8fOfvYd33/0J3nzjRzh//iHM7V1ATR3V0GJE"
        b"DeVClYa4jDz9+Ogo5ucXYPK70JPLomskDmXAho1O2dvrtOIuqdS8ykf561JmXDXb+c0ShcJZ7FOcE3TZLqi3hRHtDWHLlg7s"
        b"XdiGxmwGbpcb2fYmWEjPjbtTcB6oRflsLWQ7UtDNpWDfk8KO/bvx9JNP4sMP3sf77/0EL77wQzz+2MN45ukncPi2W7DvwH7S"
        b"i9BixmlpacXU1A7Ek+lFryurccGc9oFbUfb7AqPoEEssF1Wrq7+wZ6hyS3JXyxllK5l6WQczqnlLnHPBuaUSjf3V2EEzMDM1"
        b"AgvNe7nPDP1cAsa5NNxTaShHSBcW6uHYl0HrSC9yI8M4dOthPPPM03j15Zdw5PbDOHnyxOJ9nvx9nUi0Cm6/j15nFjOARqlc"
        b"nA0Weel1DuEzDKUkZJD4vn2xe/3//bwTzQSLJxcVWqV7S+vKP1aP+REk/WvPZWCwURarD5G3IU6mPjVW+RazSd1gK6yzDWgb"
        b"7sHIthEMjA6iifT76F2k9Vu2gsUVQKVSoqOtFdFkNex+N8p1ZQiShtZ2ZyGKmN4v0Ag28/majZ+X1y/WkpdYvsWQSj0Mv/I8"
        b"v8N8QTxOmk5ehtUbhDLuJs8TQmVNFXQuE0wJN8w0C9VtNahvjKNvuAvJgSa0jHTD4/dQtg1jenoa3Z1d0Ec82FhG3r+pFra6"
        b"0P+s0QvuKBIIlHpW5LrL8dk3QYl8bZFO3MmMqd8UbHZCMl2NrbfvQmtLFjy1HOqRGMrn66Gfb4SltgLGiAPh9ihqaW4GJurI"
        b"z/Qhlxui3KeHiC+AuTOAgmoJ1tskL6xT8uNSqf57+dm7nJ+ByvssFlcmLjRJ9/IbjR+Fb25Fxd4OsCn7Ne/pwcGDObh3NlBG"
        b"IF+UtiJO2Sdd58f45jQqAr7Fe5lBvxc1bbVgVSp/WWySbeNL1cwUL3XNki/NwlXCQt13NkpF3g1uyUOSXuef3Le3wjEeR1dn"
        b"Etmd/dARV7RtI07oNGKDXYhwQxA15H1TmQQ8DdFPiu2yE4Uikd5O2X3Jl3TlZ0LIUq4pUgu7WFH1W5qJEMx7GlB/tA/33Rz7"
        b"06422X/eNuv9k7DLijUxJbRJO0RBw6urZKUNklLtsot9v+pvtWw827VMgUS60SQ6IGg0fuw/kMHtD2z69PiJnp/tOtZ0oWzC"
        b"D0ZM9eu1BsGuEpGc93myyuU8EwqO6foiET9Q5JE+quxzfRo9RLre6/ykyC17gCmXu3RC13eWAFct+TteeR7jcpVFRUpJPduu"
        b"mihSyhI8nraA96Xit4vxvFjqGslyydfzHLHkyrqyrqwr68q6sv5G638BRcKeyg=="
    ),
    # 39435796bc0a64eab1531601c4cae66ef0ca9e60cee87d0a70fcf8f7a6295022
    "PiNet": (
        b"eNrtewdUlGm2rdPPnumZ7pkO2kZUVKIEQXIucs4Uocg5g4AigkCRBCQoKCAqoARFVBQEJAhIkJwlSJAgOQiKuW17369Yt+f2"
        b"e7PevOnbds/Mu561vlXF/1d9VfucffY556+fdev+Jex3/4wPBfC7dR/to320j/bRPtpH+5eyz12Kt7CFNkvxx7aaiyZ0uAud"
        b"6vDgO9FitSekQf4b75od/z9i/pKW8zXfiXYrpQt9JbTcoUX34nEE1y0gsmkZEY3LCKpdgOedxzC5OvRUJqWnliuy2YvJq3L7"
        b"vz9y+nqBqBZntfS+EbeSScQ3L+FG/zKKBpeR17uE3J4lXO97gsyuRaS0LCCpZRFR9xfhUDgJudQHc/uiW+lfO1R8+e+InPtY"
        b"5V7F5K4yy+tjiK+bxpW2aVztmsX5lhnkds/h/vQLNMy+RNPcS+T1LcG3dApHyTpZ8xjRdydw8NYo9LJHIJPU2c1NrxH/Z/Xw"
        b"tbVtW1u7+vh7+kelewaGxRra+1jy8vL++PfeJBFeL2pfODoR2rSIy52zyGqfQXrzFG72LyKobhFeFbO4N/UCrUtv0PrkNc60"
        b"zMHq1iTs8ifgcH0ULjceIaBkHD75I9A51wXLaw9XpeMajX4r0F19w/yjj+fCp+aWmuaerDyZX376funpc0wvLGNiZuHV6PTC"
        b"4PDk/LmWgZG/iQuPX5WAfeGj+SMN88gkHC96tEJ4PoeAslFk9SzgZNsiDtUuoXnxNWpnXyC2cRr2xY9hWjgNvbxxaGeN4DDR"
        b"h6wH5LX3J0EvHYZ75SRsS8beyp5q1f81cXf3j4nOzC/fXFl9+fY9GaTefv8ez1+/wcrzl5hZXMbYzAJGZxcxOr+CyZXX6J1Y"
        b"eF3RNsDz4/s32RVspqZ3D3nUzSOkaQZ5g0/gWTQGq/xRxDXNIrxuEqbls/BteoLi8WewvjsL9ZJ5OJRPw/T2JBSuTkI1ZxQp"
        b"nYs4fm8cpwhnkjvncLh6AhZlE7ApfvRUMLSG/0PjLigo+PPU7Hzci1dv3rz/ASCPePHyNV6/fYfX737A0xdvMDY9j8GJGYzM"
        b"LGFs8TlGl15iYPYZqtqGRH7cRybqfpYb4bZNxWOc6lxA1tAKPCpm4F09jzszr5DS/xSG9c9g0vAU5rWL0GtYhU7dM6hUPIH8"
        b"7QXoF81A8yrh/Z1HcCsYXFtxZJ/wxikY5j+EbeUUTPL6m9dR/37+/Syudw2wLT9bbSDhxvMXr7Hy7AXefPc9nr98g4npheEH"
        b"QxMpjZ0DlnebumTLa1slqhq7tWraB4Nbh6YrantGQun06vWMfdi8y+X103vf25SOw/XeFBK7F5E+/AypAyu4PPYchbOvUUp8"
        b"4N65ClrXK5h1v4Zx50voNK9CtWYF8neWcKRmGu4VU7AsGEVo3WOEtc4jrJ2spmlY3h6CTl4/nKqmoZjc7vohsPcMjAisvnw1"
        b"TkKOpeVnWFl9geev3jJwt7Z2DxrT6al/+gevOvxONqq+zJHkrXXpKLwbZhDfOY9jtZPIGn+BAoI7pn0RgaQO+HY9hVnfG1gP"
        b"vAbtwSvotr2Acu1TyJQuQebqBHyrJpBB/JU0+hzRpFYGd8zD994YbAofQuVsM0xvPgQtr2/kW5fqL34J9o6+4X1PX7ycfEdy"
        b"fI7k9lqOLzx51d437E+l0n/PeE1idslfSu61qta29/k3dg0mtjwYjm3oGXIormtm++le291v79c/1/6dT9kjOFaMwovk/qme"
        b"RcS0zeHc0FOiBbNwqZqCbvUiaK3PYEGwWw6+gVHvK2gT/Iq1zyBB8CsXzyOgYQ7JA8s4eo/4omYCQR0L0EpugmJ8DZTiq6F6"
        b"pg6OpWOQPdX039bCu83NG2YXlnu+I9in5xbxhGj72NTcTHVjhwLjfH7+3Q1NPQMhvSMTY4/nlrCw8gJTS6sYX3yGkfmneDCx"
        b"8Pxe5/DRH/fjO1YRYJrVBx+i1fZ3x+DRPIu4hytIHyMaR/RP/NoU5MqfQP3+6lq8DXtewpDEXofwX7VxFXL3ViBI8j+ofRlX"
        b"xp+DktYP6aROqKc0wTS7C/bXe2F+ow+6WR1QPXWP1ItRaJ1vz/7v4h8cncx6++49pmYXML+0gkePZ2fKqpoEGOfqW3vUhidm"
        b"h5+9fIunz19h4ckKRibnMPh4HgOTi+gZn0ffzCrqesf6f7zGJx5eU0o91wb7wkE4VBL9ap4DvXsJ1gXDELo0Bokbc6CULEKx"
        b"ehmq959Bvfn52lIh+idf8xRSxDcCt+ahe3MCdKL7/g0L8KiaBO/xRnAF1YLT9w5Eg0tAze2BZlorTK/1wTina2gdJeOzn4u9"
        b"tfuhwQLJ9dn5JTyemcfo45mXd+vbZNfOdQ04Ts8vv10lOji3tIzF5VXMP3mGrsGxVy29w4MN3cM9Db1jc60js68rWvsPM97D"
        b"RLRYLKx6RDm6GtY3+yFzsgFC0U3QzekHx6k+CGSMQ+TKFCRuzkG6ZAGUu08gV70CWbIolSuQLHsCERJ77isz8G9aQs7kC5L7"
        b"q4giOeBJdJThQ+Nr/dBNb4NeThfkYiuhTBbtYttL9mM1u38O9urq6i8GhicGllZWCe5pTBHuk3h7Mc7VNXdbEK6/X1p5tsYL"
        b"Rr8zODY109jZH1BQVc9Opa9pwifpeSXf5t+t+2v+Mx8u3iISVr0s4n8HFpe7sMe3CjsDmyEU3wHmE33gShkB/6UJCBIfCOfP"
        b"QrRwHmJFCxAtXoQIeRQkcefJnQGtjPRLE8+RQrBHD66ATuaCQKIhns0zsKgYgy7JA/mYSqidbYBazF3IhJVBkF4p/HPw17Y8"
        b"cJ5eWMHY5AwmCfbOvqF7dDr9k9LKxgPdg6PPGTEfn5rF7OIKugdGCq7c+q95NCaz7HMHB4dP/889OX0qd4mGVb7gOngbmmfu"
        b"Qy+jEwLRLeCNaIBwYjc4Ex+C4+wIeC+Ogy97Evy50+DPmwYfWfuvToM7Zwp8WY+R2L+CVJL7sUQvQ/uf4CjB7tE6B9uaSdCK"
        b"h6B99QGkQoqhmlgD1fhKCPoXgc/vDuVnxP6z5u6H3VOE98Pjkxgcn3xXReo5Ob6+uqmzYZIcfzQxueaXlq4Bhrb8L+Kb9ZWN"
        b"Hc4NnQP32vpGJtr6H/U2dA1GVld3fvXjvmxkThULq3zK7l6IHXbXoZl0H6rnu7DdvwlsIY3gjO7ErrgBsJwZAUfqKDjTxrCP"
        b"+IIzYwIc6RNgTxsH9/lHCCV6ETP0DCF9yzhCegePtnk4NpC6XzkG6s0BqGd2Qj62GjIBN8HjlEXwF4PvaLnEP4o/v6iGs671"
        b"AcE4Rer7PFq7+ssYxwvL71v1DI3jEfEJI/btPQP36RkZnxWU12/r6B2unll8imlSHwfGptA59Bh9k09QWtf51/6DxbTkL+Kh"
        b"VZNcnoXYZnMD2xxvk+9ZB87QJlBSeyF4pg8sMb1gOjGAXScHwXx6GHuSR7A3+RF5fITdZ4bBeeYh/EivE0iw+5De16N9Ac6N"
        b"M7C99xi0O8PQIbFXPtcMhZM1UAgtAr/7FQgFFH/H7VvE+Y/3uPV/Lq9rLSc5jYGR8feV9a2qqampn5bca+4YmZjG0KNx9A2N"
        b"viquvs93+/btPzV39jcwNODR4xk8HJtE7+gUukam0Ng3hoLaNvWf9j4SoXcbDvgWg8kyF1vsCrDDtRhypxrh0TBF8ncWzkTH"
        b"+M/0Y0dUL3bEDGBH/EPs/HERbjBFPoBMajcOdy3Am+B3InOCPZmDzUk/YUA0Ve1SB+QT6yF3gmhfdAX4Pa5CJPjONLPVza9+"
        b"Tv4nJpb8obyuXfdOVYM84+/MvNs7S2ua3w2NTqzFvqGtO4dxvKjyfvjw41kMjU1giPCl5cHDxbL6tpiSujafgrv3jRmYf7qv"
        b"OL08QSz4LpgtsrDT+jK2OBZCKrEFtmRucagnPS2JrQ/hs+qVYXwb3IFtET3YTjAzHSePEd1gCuvEdqKZwnFNEItrANuRcgiG"
        b"VZKevw9al7uheJZwKaoCCgS7kGc29nvlE/ylFb+0/yVz/O+LKuvOdfQ+fNfZ+/BJQUUN/6X8/A3FVU2LDx9NoP/RGFofPHyc"
        b"V1zB8/f2EfIrVZElesxrew5s5mexwyoL6qROmxQNw7x8DLakD3YiPaBD7RTkLw6ANbITmwNbsTWoDVsDW7A1oAnb/BuxyacW"
        b"G90rsdGlFDvdCqGV1Q5Vso9s3D1IhxRBOuAG9pichUhQGQT8S3w+1Ax0vaSCP6+glIXx/FJuMVtJVcP7IaIHD0cnUVx53/xv"
        b"uv0x+mdV6TTlyksW20Ff9wk5sl6aXtwj5nIWLAYnsI2aTPqVIhiQvDXI7wetZASWd8dhT/zgRnpj1/vTUM8awObDddjCWIdq"
        b"sMWrCpvdy7HZuQSbHQqw0TwXEsfLoXS6HtLhpZANK4ao9xVw2GVCNKhkld2tcPe6X8EYv5/eKK6i1bf1NN6ta0l1T0z8w3+d"
        b"q17fkusidDNe3/NarFb09WjVcCd/JW7xM45igkFpZ8TcL/ywSysCW3TjCQcuQCOpBjrZndAhfZvhrQHiBwYfRmFDdE01rR2b"
        b"3cqxhWDe4lqKLc7Fa7g32+Zjk8VVfGtEcAYUQZbwXiasBErRpZA5kguFyHIc8CtK/a0vhLXdduMoPWvsVJioHZEfpx6THKCQ"
        b"GeojV0k/5zKZkOSA2CTndyqB57HX7BS2GsdhMzURe63PQSOhEtoZLdAkvbvu1R7o3+hf8wWrFwNvIbYylt0tbCG1Y7NFLjaZ"
        b"5mAjNQNMxmmghN6BdGgJ5Al2qYBrUA4rhHjonSVmp5vMvxXuvgrPnaXJBtYFCTrBxWf0jif6yaT52Uv3eFpQ3lkayePYMXNE"
        b"hBnhVJw5tEJ8weObhb2uydhmfhIbtePB53YJWmdrSd9WT/qCZmhebCecrgGTTS62WV3FdrK2WVzBVrNsbDbKwCa9c9iglYQt"
        b"WgmQCipYw64QeRu8ZB+piDJw+dyy+y1wj5Qd2lSRZmJYkmQQeue0bmQaXSExxF220cNC+rUNVRqqilLg5t4PPnV5qJ9wgfpR"
        b"Gzj4WEHsYCB4fIgPHJOx3SAWrLREyIYXQzaa5HLCPUgEFmCrXhK+1T+PTdQ0bCWYtxmmYZNuMjZqJGKjajw2Kp/AZvUThPcF"
        b"UIm9gwNemRAILsZ+31spP16X/bVwTzZ4fVOTaa5WlmocfCdJNzIrTCk+2luuxstS8pm9sTSomnLg5zuAPdw82C0nAh47Xej6"
        b"ukDWyRQSdnoQstYFm9Vh7HPLBIvtWewyjIck4a4M6Vukg25il0ECNjAwqp3EhrVFnqvEYqNSNDYqRmKzSgS2a0aCSTcGAp4Z"
        b"4PfKwoEg0vP45l/+lsvlCwEBh0+pVCqjN/3kQ+LurD74VdNlR8Xy88b+xQmakTdiNWOTApRKfKyk5h2MJUHTk4OosDBY93GD"
        b"VU6c1CEFsLqpQNjXFJoBzpDwoEHSyggiiqrgFJMEh74TONzSwOKUDsFDWZCi52MPNRYbFMIJzgh8LReOLykh+EaWji+l6dgg"
        b"F4JNSmHYoRUJVpN4sFsng8szBwLHCr7f756ZxiFqzMwhb7GBXcvmz4zrMwwffAgeDDfR/9KWZyNZlmRwqPiM/onyswZRZwNV"
        b"8n1tpaYPWlFgRXJcUkIU7Fy84KCIEQxyYHVRI/VXGyJHqVCKsIfKcUco2RpDWVkTkhQVcAtIgZNXELsVNLDbKhw8hy5DKvQ6"
        b"dpsmYKtuLL5RPQ5GnTDyz4Bn3A2IW8Zji2oYtunEgMM6CTwel8B35Brpc7JnWPXpJ3bwKEnvljTaz0GxWvOBGNXrj1Rq3gfB"
        b"35BtrVGTbnLqbqr+ifN01dxAF9lxPwdFOJkqQE5GHNy8/OCQFAa7oRzY3NUhHKIH+QgaKOHWkD5uD7V4Z2hEu0A/yBmGtuaQ"
        b"U1SGkLgU4YECditR8A1FAhsU9bDXnA5uzzRwOKWCGp6NuPx7SLrVhMTrDUi4Wg3/00Tfj6SDzfnCe1arUyusWoebdgrqRTPx"
        b"qdntENbXYRYxEt0jQmPdK26+iVfJ/HMKhb4e6375vU4NmTTl7Aj1G1HeyiNH7OXhbCoHDWUZHBAUApvgAbBpyYDVVQMCgdqQ"
        b"izSGRZIdbOkO0LO3htZBc5gnOEPvjBskwywg4mcOHgttsBiqQsCcin2qytilIQcpVSlsEhUCi6IWkm9WoOjBQ9xo6kHWnRZc"
        b"KmpCZlED8krrcKuiFomZ+W/VTFxbmXiUzu0U1AlmEtSzZRLUV9slanSAWfSn8f/l/P+WyvWFo5XmLX9n9R98bJVgpCUHERFR"
        b"sPAQrqsRfffUwj4/LVJ3DGGUZA2HaAfYu9vBwcEJNJoFVFQ0oWukDxM/C6hGWYM/0Bj7DhuA3VsXfAeNwGysRjgtDwEdBbCo"
        b"KYBLWxGBMUG4mJ+H+50PQOZqVLf0oqqpG7XNnWQm7UZPbw9ycq892yti6LON39Bkq7Ch8k4RqsAuYfPdLFLW33JRiAY6OHz6"
        b"C/VvvUq6u4neOZ8uSQ15aClLE65LEtw82KciCU4XTbAd0oDgMW2onTKDWZw1zJxoMDezgIWlNSytrUE1MoG6lg7UNHWgTpaW"
        b"sQ7E3HXA6UsFi48BuGy1wCctDU5pcYg7W8E/PQd+ySmwJrXCxNUCvsd8kZt3FT19/Rgdn8DA4CBuFZXA92gADh459E7am5a3"
        b"TVVHaTc/bdcuKbOtfBSrrwQ0Hf70S7GLJbmwBOYfqb5yywc51w9Dy0cPbPKi4FGQgoy9Ebi9dMAfogPpE2agRFrAKNEOWl5m"
        b"UFZQhq6BAUzMzGBMM4W+oRG09Q2gY0A0UFUdchR5CFrqgumgHpi99CDiSYOBhRlCo0/i+r1W5Dc8QDHh/PWyKoTGxsCEnKMa"
        b"GiA4+BjyC4vheuwUVGgesDwYjITzGUhIcIHVccOpPd7G8oxcZ+D+EJxXTHY8ktl0AmXpdqul6bar3hedwOSrC4GjJtD0MIc0"
        b"nQa5BHOonraG9jlnaJ13hf1pT7h4O0JPj8RaQxOGxiZrPtCjUqGqrgE9fV1YuFpCOcQK7McMwOKnBz6y35XC6xgYHkZtWw+q"
        b"mztQ1dCMyrp6XM7LQ0Y24YN/wNqeLl7+4FF1hWPYJZy+WomIjHL4RQTC/owp0VjLYx+y55FwVTNUjTF7537NF075wTh2IQCu"
        b"p5whEG4MVWsqTB2s4ZriD/10D+imOcEg3RXGmR5wzPLBwRgv2DhYQVub5IWaBnR0dGDpYAGnGE/S59uCJ9gAurFesEgIgdAR"
        b"U1j52SHqVBRqau6hs6sTpaUluJ5/HTW1NTgWGARbOwfQTE1x9Kg/BJRsoe1zDib+F8iMnw/9M3WQDTn+hs9ESfFD9jlcTGLf"
        b"cMlLBPHbKU6oJtrAJMYWQacDoHjKDgYkLx3tbWFlaY7wBDo8c4Khm+4OnTRX6GS4Qo88d804BH0fC+xUEoF1uCvMz7pDnnDF"
        b"8Jwn0spy0f2gF/dJrLNvF4CeEAbrgzYwMjFCVGQE8UMVEk8nwtLKBsJEZ01oNOgZG+Ko/xEoamrC2jMI7mEJOGB+GPsdLr43"
        b"Sn4Ardi6G+uUYj7/gPekfMLwAcd+MWUuTclMIS/1Z8pnSEzTvWDob4+zSREIDfOHMeG4u7sLQs9HgJbuB7XzbuQ1nsQPbpA+"
        b"7QzhODuopLoS/7ggJC8Rg8MDWF6Yx/j4I3R0d6K9ox3lFWVISTsLT29PaOlowsXVBYpKypCVk0N87Akkp6RA3ZSKgHAfeARZ"
        b"Q95cB5LWugtccmKZu8UMXffZZLSbXRqGUtjdEx+6zxcQEPiUfYfENhYhUVNeY0qtRIDuDwrRNNiHmCMmxhepKVE46O0GYyMj"
        b"eB4iuI/ZQzvNHdRLHtA46wG5ZHeC3w0GaW5ITEtFQ309ZmemMPl4FM3NDaiqLEdTYx1ycjKRln4BFtYWxKdG8PH2xunTp+Hg"
        b"5EL0wxAyjvrQ8zSFmIXqG1ZlkdK9+4Xd2PbL6HIcEBHYLm4hphhS8UT3ZOMikzL9m19j3mFiEvvjPhYhLg6KKH2/tfyYVBjR"
        b"9EgTeAbbICH+GFlh0NXRhRpNG9oX3KCXdhDGp92hRGY+rTRv6F1wh29kICKjo3CJaFpLSwsedHfgcvYl3CY54OrmDlFxCVjZ"
        b"kByhGa/hlpVXhIKsLIwdzCB6UA0cumLdrKLCvqxc4nxcXJQt7Pz82zhFpQ7s4BSSVg8vHVePrv2OWefkrzjz0z/hY6Z8xcYj"
        b"qsChLpF9wF11VT7KGEZ0YxwOd4Mq4a6epwXB7wuleDdo2BL9N6HBnX4Y+ik+8Is8hqi4CIREhRDOeOHK1SuIioqEkKg4FBTk"
        b"cfSIL2yc7KFLo0JZSYn0EabEvz6E6+oLrLLCiazMvCLsGzf++a+/pzpmsIo5nOYQd0mhm17o+UHU69rANlL7f+2Zn0KhrGdh"
        b"EWFiExa15DKk1Iv6af0gecIEB/yMIRRC6puLCWhEG63c7KBE1YCaHdH7ZE84+LnAi9RH+vGjcDpG+BDhByNjKqytLHCG6J3/"
        b"0aNrPuNWk4CTD9EMT/N3bGqi5bv5+KgHKGYsqqEl/CLHbrNK+OabUvxvF5J8X9WJq3+qFVP7VsrvNvYbhjNq4CfrfiMTIznB"
        b"wSHGwyYrFsJnqzgmHmEAyQQbnMhOhJeXB5ltKFCJcSR64AOtcz7QcCa9g40BzH2t4BZsi7A4D4SEBiE0NAzKKqqQIPzXC7QE"
        b"pzMF7LqSA7tEBf3ZmHk4yEf9QTusMNM+88F3mnF1r5SjamGc0gW9+Hook5lf1D0HXLr+t/jEKXyM2Pymdy6SHpNnp+TXbDxC"
        b"JCekssW8NJ9bZh2GacYRiBy3xOHzAci6GALTs97gJP2+or0G7L1ocPGgISrMGRYWNAiQGcqMZgS3AA8I2iiscKpIXGDhEZNh"
        b"4N5jcYnN9VL33eTyQdLn3cA2lRDw2F+Cfd4Y1EJKsI+WAE7j+O+5Fc3NxcTEvln3TzJGnWDkxF5hYUt2A8la6UD9H4xyD4Ma"
        b"bQtfXxscSqFDNdoYh+KoMPZTB6eeOMzdTODsYAO3g84wOWz7nltXpoaFX9CcnV1iG+N3xRtlNdIXbtV3XGscR/qdTqh7peGA"
        b"Sw5oqR3QPl4BXqtz2GeWDDYV73w+igrzun/S/xL9b9rATPmMlVWUk0VGJIjPSm5MKdaC9Iee8LlJR1m2zfuzR2VXclMMfhD3"
        b"0wCrLckPVwOIm6k+2im2P4SdXYRXQEBzTb+iLhQYl9V3vqts6ERxZSNiLpbBPqaI1NdrEHXNApdZEnjMThPsXkX7xRT4Sc//"
        b"+3+h21p/J7BH4Us2XiF5DhXxK2IHNV6YXXTH5Yrg9zduB84m5R/8QTnWGLyO8s/3qIhcZt4vrCzARtn4n3PLmp3JKcm+kF+N"
        b"9IJa5F29ieIbtxCSdB0i5jHgtjwLAbtUcGv53ODlFeT+F8P+kzpBX8/FJbmTRVjYbp+BVJMcnfreLscdiqHU91xU6QbGcQ4O"
        b"CjMX199+/7iMm/T0i2nfp6ZfwrmLuUg7fwHhyXlQcIjDPsPjM/uUbIJFeEWYPvT1zV/DeHmVPufkFD3AIil6hE9LJplDUtyH"
        b"lVWIj3H8/8YfbhGtzeY2dj4hQX4Pc/JuISsn54WlV9gVXoqRJ5uIiiSFed1n6/6NjBEnBt6dX/J8LbBN4E/r/h/X5Biv/3qP"
        b"wJcHZLSlDtMTYnStvO2/2sJBuML1+3X/g+w/6/kX65iZP1v30T7aR/toH/Aehv/J2P8DN7pUKg=="
    ),
    # d48b88f3bd3fdfce64dad3b75907744c4827c111dba6fb30b6e853cb384be8b7
    "AmiPiPlay": (
        b"eNrtWnlU03e2dzp9M9NpX1/fzJvpTKusgSRkYQkhZAEChECAEAiEfd/3HdkhUhRQwQUFEQFBAUVxQVQWEVFccUVFwRVB3G1t"
        b"z3Sm06mf901q58z7671T+0Y79Z5zzzckYfl87ud+7v39CICfzXsTb+JNvIk38SbexJt4tfH2TxE0J7bh14rVh1vc609esMrd"
        b"ts48Y6vkPa9lv/+p4Lcp6LZQtF6CfNMVONceh2/bRcjrTz5wqTnUIyjpTaGFN7D+lbUhqRpUWuVu/YuofN9Fx9qTkDWPQ074"
        b"8Omcgl/HJLwbT3/lVjt6zqFisMYio8tlnuOS3/4r4ZdVD2c7VPR9baPuuevReAbOG87Dcd1ZODWcg0vjObg2jUPRNgGf9kl4"
        b"Np2Hy+qjc05Lh3ZY5e2O1w1ZSyc/4q0fNf4Vhxq8ttyAdPVR9I9P4+DkPdQM30D01kuQEfx2a8+QPA17kg4kndadg1vTJbhv"
        b"GIfz6mN/dqwaHrMq3lNFT2mXfOC54oMfHf5Vhw+4tV2BvPYwJu8+wpNnn+Pxs2eYefwpTtx8gA3HbyOlewJuDWcgWHkCvOrj"
        b"4Fcfg4CksOYExLVn4FR3nnjHKVgV7J62WbS3WVDUm8JM7FzwumOnUFJ+Kas9OulEahm8/ihmHj3FnQePMfv4Ke59+hkefvZM"
        b"y8f9p5/h4swjbDtzBwW7J+C5bgy8paMwXXwY5iQ5JC3LR8BdNAjHunG4r78ERkTdMPkVr/U1vjC56SPnNSc+1eg7pe0Ewfu5"
        b"loPb9x/h1r2H2vPOwye4S7Sg4eAR4eMh4eXa3GP0XZxBxb4J+DecAm/JCJglQ7Ao2gfmwp3gLDoAfYX68GuPv3C3pWTtyeeC"
        b"mmNYvOscwfcZph8+1uKde/IZZl9wcWPuAW7Oafh4jJm/86HJp4SnRxi9OotlvRdhvrAburJ8sDO7oO9Rsv5VYlMzGO8ddxFl"
        b"jruJB87JbEcGxLzldVyWwf+Y/eo9Po7158CtHEHTwQk8/vwZpon+NVhvEsy3HzwiPvBUi/c7XVy/+wDXZu+T8772PbfuP8Tc"
        b"48foPz0Fi9JBmJUOgJXRhY+lWRmvCnudiPWf572ch/9UmIY/5yXjqdIJt2ws0G9tPlNvaWr+3fsEi/blOtSfB7f8APacvkFq"
        b"/vTvep8l+S0XD3CDYL5J+kGjDQ0fmlPz/OSdOUzcnsH0feKTAxdALxwAu2wEJgktmG+f6fqq8I9KhUv+lBCCv44M4MvNDXgS"
        b"psRNoRmOMI3RYcMfUYvF2n1O+En/BpvasxCUD+DE1KwWt0bPGrwazU+/8EItZvJY89zUzBymCO7rs/dfcHMfM0QDZV2nQCX4"
        b"WephUENrv/qjbSL9VWBXMRi/OCMRXn7q54YvFuXgWVokHnpJcM2ajb3G+ugU2/y1VsynaetfPniQV30SDov7cXXmAdHxt3XX"
        b"9P000YHGAzU6v373nhbrNNH/d/0xeecuLt+8g4mbM7g1dx9x64+Amj8IVskBGPkvm/0NL+j9V9L3YsZ7R0ScmVt8U8w5C3FP"
        b"KsRtoTlOs4zQob8A7XY2aHG0485Tdf3cqqx/ymLJEfisGNLiuj77Aid5rOmDmUdPcIekxgc0PExO38WV27O4Ss6pmXtaH5gi"
        b"qfnas3oIxgQ/u2gAht7lR1+h97+1R2Rx6ATLGOfYVFwgedzEEN0Ee72+LhqtOE8aOJz/0kvs+oOluv+ZCalXYuMImfPE+x88"
        b"0up5itRWU99rWj4eEo97pE2NB1y7+y3eS6T24zemcWV6FmNXb0NU1k/qT/Sfv5fMvtLWV+n9LXyOZ6epCbbo66CT4G7Wm4+1"
        b"FH00W5iimkGt0l73pnXyLEoGnzNIvSTl+9F97Aqp7RzmHj3WpsbXNfg19b58a0Z7avxOU/PvcnJmTquZvrFJmObvB43Un5m1"
        b"A3quhXmverZXs01S6xnUJyv0FqCG1H01k/6XGlNGQ8b8+e9oXjdN6/IzKz0IZmE/GCTZhX2QVQ0hu+0YukYnSG1nia+R/eeF"
        b"9jV1vkjqPX5tmpyk7zV9QPi4RfqldfACjLP3avEzkjZjgXSh5+uw36RJxKJC/4Cv0t3kSHOVp/7ja6YZ24pYJcMwydsPk/w+"
        b"bRrl9sGQJLOgj3jiAFKbRrF5+BJOT05rPe72PTL7Sd9P3JrF+PVpXJi6hZuzc6jYdhIGmXtBJ/o3iW74er5jGvt1wB+fnqe3"
        b"tbv7y7zSRUgpUiv/8TWzrO0bGYUHQNPULWcvqDm9cCzcBmnpTtCydkEnoxf6WftAz90Hu0V9SFp/GC2kzicmbuIG0byGD80s"
        b"vHF3DsnEPwwyyXvz+kELW31/Pj/jN68D/qikLN3BAwe+XFK1DJl5haoXT/+MvjTOyDRryyl6zj5QM3tI7oFRWjcau/Zj38AQ"
        b"ljXtQH5jH+FiFwyTt0EnZTf0CB/G2b0Qlu5HbP0IGvadxbFLN3D19h0olxLPJ/gZeX2gBCw7/TrcE8BMzTubVkTHDg0N/K1y"
        b"6XIsJPXnrg6xK25NPVDdkPClVXYrjNN2gZq2E8bpu2Ca3oWe/hGsbN4OZlQ9AtQd2NE/ir2HxpC3bj/s87tglNpNuOiBbhrh"
        b"gnAmKt4Hb4LdLHcvjLP2gkk0RPFesuWV4sbw26e3RFgcb/ROqCtWdg4O9GFxeSUCShKv+NZlfr2hOwdVZaFanzJO3k5yGyjJ"
        b"3RBldeLw6DEUrGyHTsRGfBy2EU09x3B3ZhoTE5cxdOgI1m7ajaglHeCktsEgaRsM03bDMJ1wkbEH1KxeMDO6QfFcpH5FyH82"
        b"vieZNtYeErV1iWxZcqjjoI+P59N9e/bgE7UaysAgKFUqBObGwGNFHqiJW2AU36FN/bhOyAs6cPz4MYSrm6Eb2QpqbCv2Hj6D"
        b"iStXMXp8DL39B7FlRw+2du9CyQrynpB1MIxsBiWhk+Dv0eJnJLZDz63Y/5+N/NpwyvyxtsCQnVWysuJk953+fsp7bgovKJQ+"
        b"2LyxBbnpabCRSGHnIIXE1R3icF/QQsthEN2mxaAT3oQQdRsGDgzAJW0tdMNbYJHUhoPHxgj2U99i39mLpo5taO7oQmZFA3Sj"
        b"2mCUsAWUuE2gpms8sxe0yPpv9KRpvO985v97B7x5oODDU+0hyr3VLqXLs1y3BPt7XpN7KuEmV8DXPwAK8jgyKgq2YnvQWWaw"
        b"sOJDYOcAidQNYpknTOXxMPCtwMf+axBVUof1LRthFlaD+SFNsM1oRd/QIeza24/27buxYfNW1Le0o5mcoQVroRO1GZT4TqKj"
        b"TtAydhH8PTAOrvlU1zZaX0yur8Ri9dsqlernarX6LfzAn/WYPZn/27NbImVDtYrCNfmy5shgr3Glt+/ffHwD4OmlhJ3YAd4+"
        b"vkhKToGvnz8EIltweQKwLSzB4PBgLbSDSOwEO4kLBFJP0B2CEJlZgooVtVBmrwUtYh3kua3YtrMHLe1dWEdw1za2oq5pE9o6"
        b"uyDPIPij20GJ7dDi13goPXM3jP0qr1KFHh9xJKr/YEtD3hWLw3/F4cT+m4YDTb4s7lvD6g9OdMQ5HWzwL+hb6VWZEac85ufn"
        b"/5eAoFAEBAVrMfuo/Ei9HcAX2iAwOBQyJyk4ZhZgkPov0DeEPpWh1QGXbwMR6QdbogV7Fw9I3JXwjotBYUUl1jR3om7TTjS2"
        b"dWD52vVYvqYBdRva0N61A1u274AwbhX0IjfBKHozaMRHjDX407th5FU6YmjBpzBEch221Ov3Gh74fNU7Gj28wP+9dHDthPr9"
        b"sc1hwqG1vtnD6/yXDTeqyrOjHM8GhUYhNDwCwaFhCCEZQDzO2cUVKl9/OLu6QipzA4tuAr0FC6BnaARdklQTFljmlkQDthA7"
        b"yeDg4g4nNy/ChTPYUjtwI90hSwxGckkRwb4O7dt2oHvPfrR2bsP2XUQPHVvBDK6GftgGGEa0gJqg6YN2wkM79KWJPboUS3Ma"
        b"x5XFFMgMmY4eH/JkQe/LZLJfvgz+423h8kPrg2uG6nyWNallnYvTpDeCvUTPncjfHk76OyYuDuERkYiIjILCywuu7nIEE15i"
        b"PDwQa2UJR1NTMDXaJxowppH6c60JP3K4yj0hcXaDKXmNwmTDxsEJzp4esEz2RnR5AUZGj+Ly1as4dW4cg4ePobu3D9V1TTDw"
        b"qYJOQB0Mw9bDKGoDjCIJF8FrQFP5fSGIl2/XtbdXGrPENLZYNl+jAeIDv3gZ/Z9sDnTuqvLqqlnoPpUT6fA8PtABLlKxtp+5"
        b"1nxtvROTkhEXH4+o6Gh4+/khR2yLG+Ta/4GYg4u2XHgwGKAxTWHNF0GuUMLdwws80gOGVBPoGlFhwGDDWiqBf1oMdvftw/Sd"
        b"aVydmsLFyxM4e+Eijpw8g8EjJ9E7eBhLN+yAY0oDDEIaYBzTClrsRhj6L0NIiOvzwnQJ0iqCnrLjlFFmZp4f8FWqdzQ++H1r"
        b"/6GU/W5KjHJnXqzr85xoF/grHGBmSupIZ8CMYwkzwoE5hwuxg4R4fTRS09IRExqKYSchrvu64qKzDfosTFDNpMHWzh6ubh4Q"
        b"20tAI32gZ0SDgQmTJAs6RnQwAySQ5YUiJysLHZ3tuHxlApPXrmH88mWcOnsBo4SDwyfO4OTpM1jf2oaPnGJAIbuCcUIXjFVl"
        b"iI51+1NZsfLTvMZYCPJ9V2kwv4Tu35LUJ/kqm7LP8l3t4eYohJDHhQGdDppMCIa7Ddim5mATb7PgWoFjxSMez4ebuwcSEhOx"
        b"LjQA+2X26GLTsNpYHzFCPtG6DCzyPboGRsQH6aTmLOjSTKBDNOBONLSxeytWtTUiNCKM9JECmdmZ2Nq1FWfPn8fFiSs4R3TQ"
        b"s7cX6enpSMxKg06oCz5U+uNjRSoWuPvAtiQELpXBME9wfshU2bt9X71b1ERRSncWDm3ZvRDt3dmQZ3qC4mANur0A/EAPMDMV"
        b"YMVJYGJG+trMTKsDDpcHK2uBlgOBjR2UZO4lRUYiMcAfCuKFZoQffUMKwU7RYtcnvqipvUjijOrVtTh/6SImr1/HlckpDB85"
        b"giVVlWSH8IWX0hNFRfnYuXMHSsgeaUl+DsOEgfTCXLiXRkOSEwS9VA+Y5ylgmeL6DVUhOEDl8RQcjvzX3xe/U33iwk2nqtHX"
        b"HPt5f0vUs6yNifgo2xMWBQFwSwsBP98HvMU+MPAgemCbgGGq4YD7rQaIH1hZC2EtEEHpo4LA1g56BobQ0TPQzgA9ijEWUIww"
        b"n5wm5Hs2dbRj5s5tXLs+RXbdCZwjtT45Nobt3d1obm1Fbn4evL29UEBOHT1DzF+gCybxipSFmYgoSoR9ljcschRg+Nleo9rw"
        b"cxgMMUVGkf3yZea8bZaH0nlp8NfJ23IR161GwfpCxFfHwLzMH9IIFfyiQhBdmwNhmS+oUTYwEJuBakbmmiXpBR4PljxrMv9F"
        b"ZP/zIv1hjo/n6xAOKNAhPHysbwCZwhPhsXGgiXjwjg5GWVU5RkeP4Pz5sxjo78Pu3bswfGgYhUXFiI2Lh5+/P4oK8qGvT7jT"
        b"MYCPUoziJfGwzPMBK9LhC5qzoJnGEvBfpub/GOwP2e/S7K0z2dFON6SrouBbEY6i1YWQrIqHIiYAkeFhCA0OQsmyAoSuSYVp"
        b"vhz6fjzoWROP57BhyiNzQcCHvUSi9QgdXX38cYEOzLiWWLRIjQtnz+DWzevYubcHBUvUhM9gePooUVGxGCMjB7Fy5Srt7mRu"
        b"ziHYyU6p8kZxSSHsHW1hYWYJ/0gVHGLcQVMIR014vGAuw/UPLzz+BwspW/ougyMS0d0FTZw012fStVFwWZcC75worK+rgFqd"
        b"S/Y9HyQlxaFgTTEcCUdGyRLouFvCgMsAg2tOelsMOpuFj3R0EBcXi31trThFroevjJ/D9WtXMTV5BcMHD6B+fR0SU5PIXHQn"
        b"3hkPBzJLhGRnXlpVgTVr1sLVn+BfnI3sTyLhGOIJhsr2joENZxGTaUt/Wa3/L3fz3zKn2PyOKhD4MHxtD1rnK5471YQinPhA"
        b"ZWUWGtctQ2p6Inx8vJGSmQz7FF+YFytgmiQhfmkOY2tT4u1E8xR91NSuwsH9+zFOdH7l4nmMjZ3EYVLrY6Mj2LxpI5pbmhEU"
        b"Gqy9XsjMzMSq1avJPEuAt8oXwggPeCQFgBfi8qWBlNtpwuU78iiy9/9Z9/jF88RvMykCQ6ZEUMgOt78lKPWCsioIqcXhWLm8"
        b"AKtqyuHu5g6Jtwusl6hgRXxBmOEJwwAx9HxFoASIkF6yEOWVFWhrb8exo0cxTnq9s30Tevf0IDomFhaWVoiIioQqwI/skwmw"
        b"s3eEo50YqpggWCRLYehhNUYVWkWZU50+Us37YbX+f/5/NVX47zQW347mJmwxS3T+3L5chYBPApGtToCL3BUeiQGwrgwHO98P"
        b"DgEKeJD9NyQ9lviUCpmLclFZU4FS0u8ZWZnYQeZZRWUlzC15RO9iZGdlICIuCspAFZyIbwQFBiK5KBP8UNc5AwduBYvFZ/Hn"
        b"89959Xc11W8x9XkfGvN4/gyVzSGrhe7PrRerYE4wmxb4QxShgCrQH4HE18UeUkhC5LAqViEsMwZp6TFQVxQgYVEGssrzyHwn"
        b"z4eFYNWqlcjLzYVziA/ozgLEZSbBMyXkK0Nnq52GXK6LmZ74g9ftswya62pTmsjYSGxdRGbQDetyJfjEG5ZuWo30tBRwxELY"
        b"fhIG4bJwrSbkKUFwi1AiNDcCCUURWLQ8BaXqIpSVlcFJ6gw+2Rvk+UFknxWBqhBe1BdZJnEYEh3xi/8Vv7af4SA9QTfn2hq7"
        b"ClqsyJwIa8tGQFMOOOXByKjPQ2NDITxXJsIwVQ7neDmi0v0Rl+iL6soUBAcHwpTsTkGk5+MWJsE8zP4x3VW4hmkutOTPV70z"
        b"70cS6hc9QeNbBdCUgkPCQq/nPh2Z8FwSgYKCWGTWlcKx3Ac51b7wXegKuhcfockBiIshWkiJhU96xNcmHjb7jTlWnlY0x99q"
        b"emzejzAYDNUvzOg8IyNbq0J2qPimZHkw3DekILmrAIObI7+pyxY9aa/1/oZfIIdBqA0coxXgB7lc1RWZZzGZAkNNT837Fwgx"
        b"Q/wezZxrR3XhtVkmu3wRtDEJW4bK/rZjd8Hsmm1p30gqfcGKdvjM0MW6kWbGFYgZqvde989qfZ+e4DLEf6DwLEPoPqKjdsXe"
        b"30S3p8K+RPk13Vs0TOPzA7ncH35vfR17gs4WMI1F5HrCw3Yl3ZafxGKJaZp7cvN+QiHWE/+K8TvxexTKTwv3m3gTb+JNvInX"
        b"K/4bGldjTA=="
    ),
    # d902a8ae899f7116eb777ee6c033b6617466b937a31d1eca07976cd22c1140ce
    "UpdateStatus": (
        b"eNrtWwdUVAmWtXsn7sxsT89M95iAIocqKIoiZyTnnHMuMhIlKVlyRoIYUFFBRYIgKhhQzBEjKmbFnAOG7rvvFzrbO2dDr+30"
        b"hJ06551fUr+q/r3vvvve+3UE8Nm0f/AH/h9g/Ofjn4+/o8e/tOmKftmiNft3H6JN8Ysvs1nTfvGPDnyHF0v52gLu7tv5ShO3"
        b"8rkTtxZyJyYKlSbulalPnEpRG6FTfvKPhrlV/Te/P5GpazGays+73R59B/sz8c1QFIUA32wLxrcDHnjabICDARLfDAXIVx6M"
        b"VLJdbfz1H//ece+NVNa+WmO7+OEq5xtvN7riWeMcPNk0F++GAvBmkwPe9NridbcV3nRZ4E4FH7vdZ+F4HAdPGubgfpPZnSsl"
        b"+m0jkRwz+qjP/55w7wmR17zR4tnzoifoHbb54tsuwrnWDDeLNXB/rQ/e9TvjTY89XnfZ4PUGC0yuN8GdKk3scJmJ3UFSeFij"
        b"ibet+sBaE7xYbopbpdo794bLWvyt486eNu3XF6vsSp5vSZrESBze9TpjcoM1Xq+zxFvCcrOIj/ttLnjb50jYiZNOS0yuM8Fk"
        b"uwHh18aQA4NfEo/r1PGqRQMvm1QxuVgdWG2AZ826317M4i5bbCz+N1kXW5x/LzfRHrUXx4rx7fYw0rcb3vY44c0GKzxp0sXl"
        b"DEUMe4rj9jJ7vO21x6QQuykm1xphcpUmJsq10GM+A53ms3A2RhaPypQx2aRCwcPLBh4dVYGlapgoYJ8d9JPS+lvCPhIup/Wg"
        b"L+06RsvwdmsQ3g74ksY98aTFGGfnsrHZXuzxKv2Z7Uu0Z8bcW2H/+F239RT2NYZ41aqBV81s3CzRxEazmU/q1KZHrNCd1brJ"
        b"SuTuqXCqhRJFTDZw8bJWES9qOPi2gY37BbKPdgZI2X74/o0OLNaucJ7+X6XWI+Q1H2/JuovjxXizJRBvtwVistsdV3PUsc1Z"
        b"/PFqI9GSJm0RSebcJhOJL+4vt3nwboOZMO+vWjXxspGNV43yVBsa2Gwr+nCZIeu3zLk1GrNmtxmIZG11FL97JZVN2JXwsloe"
        b"L8pl8bZKBg8KZJ5v92WZD4fynB82Ojy4kqUy7jpt2s9+TOxbnWdLP+xNuo6jBXgzEIC3Q6F4vtYJp2M56LES3dKiLcL57vmE"
        b"bfq9JeYP3rZT3ldoU32zSdvyeFUnjZuFahh0Fn/YpCc247vvYbjrsWZtOBWhgKflHLyskMbzUim8LpfCrfmSLyZKDd58U6eK"
        b"G6nSl0uVlH71Y2Ff8cdpv7q5MmAfjuTjTb8f3g6G4MkqB+wPlsNGS1Zx2LRpP/3O6cL9q8OKPf1es/GDt6sY7Ip4uUgOL+pk"
        b"8KJSHDfzVbHdVYLJ//T/4us+W28uOn+/r/S3j4oUCL8knhVJ4iXFi0KKXBaup8pNLNJV/PLHwj9WYlmGA/Pxpo+wbwnC0zYn"
        b"7PaXxRoTsaQP53QVBirsXDy3YKQ1ZV93uYDXJDHti3uNBg/eLOFN4a6TxfMKuv5SFm7kKGO7m+TDoi+nfdFXH698rCNn+77W"
        b"tPTuimCpD5+3XHt6xC4PyTdPyhXxrEAcT3PF8WQBC88pbqTKPVhG/P4Y2IeDZXWe90a8ebc5iGYYb7xa74KDIXLfLtf6Ko3P"
        b"5/90S32k7Z7lyZ0H2zJenOrMBhMjy5PPr42w1Lxfo3379SIFqmfCT3X8vEgczxdS/jIVMegkfmdFmJHG8Y0Lx67trMelbZUY"
        b"7S5+erg9b92W5lTLIR/ZiPGcOa+fUW94mkP4CfeTLDE8y2ThZqr8sw1OPLG/NHZDms+v1dvtwmAY9W9XvOl2w+m5HLRbSx0Y"
        b"aklO2rcqbfRYR5YQ85G1mTjYlob9K1NwbH02djTEX54oU382Wc3knbCXSFEeWRRiuJIih35b8af7V2aMX95Rj7MDlRRVGKPj"
        b"+NYqHC1yx/1KU7yuUcEzYd4l8GQ+HTOIh3Qh/tfdrkqyf2n8+2MV7Sc7vaiv0wzX5YZbFTrocpTGyOK5r0915WF0wwIcXpOO"
        b"Q6vTCPs8HFidjr1LErC/3Af78l0wUaIu9PDnJTJTGs6h/OWK4UKsBNabimGkOBCHawU4Xh+Gk6szcW5zOU73FmN7ogX6HcRx"
        b"PFQC9+bL0Xsk8TSLhcfpxEEaC7eS5b7tdZdX+Uvjv15lsgM9rpjssMOr1dbY4SWOwRxPnNiYK8z34TUZOEyYhdgp9i6Ow4UK"
        b"Wzyo1MfVTDXcL+Hj2UJpPM2XEtbuk/mieJYlgqtJ0hj25+FYCAc3kti4GCOH3QuccW4L6aC/DGf6y3GgJQWbYq3Q7aKAA/5S"
        b"dJ4MnmaQF6aJ4V6qLHod/3JzUXaA4S92pJn5P11u+e7NGtpZOmxxJZePjR5cHF6bhaMdC3C0PUuI/xDhP7BqnjD2LIrCtYW6"
        b"eFGvj2cNJnhaRPtNjiRhF8fjDDHSrygep4ng8XxpPCnXw9MyLdxZoIgBfxX6vByc7ivFqZ5ioQbO0PMzpIcja+ZjcIEXNvlr"
        b"YthHDuORErgzVwIjBR7D25elelXGO/z2U+HeWBnPOrAyM/lEd9nohcX+eL3SGJMraH5ZaYpd3iwM5XnjeCeT+yxhMPgZ3Pta"
        b"k7FveTL2tqZiT7En7mbKEFbCmcES4n5EOXs0TxSPUqfiYbIIHiTMwiM67vIQw87qSBzfWIgjHTk43J6Ng4T5wOos4fHQ2gU4"
        b"2L4Ae5anYnOeL3rCDDEQrI6jS+fi7KZiHF+Xe2nvyozS/poY3sdg7sh2/dnOJSlGR9fltZ7pq3p4dUcdxoj/G420r7XSvL7C"
        b"FHfKVNHjpkBaz8Bx8raj7fNxRJj/zD/h37sskXw/CbtaErE7wxQP5xHmVBE8TBGZwptEkcjgFsH9uSKEXQJH/EXRl+qEQ+vz"
        b"sZvw7WxJwvbmBAw2xmPbojgMUjDHLfUxGKiNxhZ6vrU+VnjOvpVpOLZuAc73l+LaUDXO9C58fbQje3D38nQ/yuP31sT64nDB"
        b"ha3VuEa4zw9UCH14lPzsQYM+Xi0zxORSbZyMk8TmeAvqTwVC/Ec6Mgn/VP0fIs8/QJ4/sjQBfZWhWEp4ivz1MRzJxtPU/8B7"
        b"L54idjbuxtK/EyRwJVYay5wU0JzqjPXFodhcF4PBpgRsa4jH1kWxGCIOmNhK2DcT9s3VUegnnfRXR2BLXTR2L0sm/NkMboz1"
        b"F+P85hLCUINLWyuxPNN37vfFXxdlJbalIfHs+GA1eU+p0HtOtUTgWaMmXtAe9qqBg12+khiuCCXt5wg5Z2qf8b8j5P37VyRj"
        b"oDocS5LtUeCri1wfTdREG2BRhBbOxcvgYRxhjhHBnajZFKK4GyeF2wk0NzpKoirEEJURJigJNkRVpDlaM9ywqTICe5alkqcy"
        b"/ZQ+fxX1lBVpGG5JJl7iCXuMUBMjy+dhtDOPaoDBX0r4y6l3VmJDUdjBNFe9r/4vNVAuMOFtb0l5cHFbDU5vKsO5OjfyMCW8"
        b"qJXF40ra6TwUcHDFPBzfkEP5n081R3VJ1zZQI8DiRFsU+uki30cLVRH6qIrSo9BGTpAmCt25uBUrjrvRorgdxcLdeHncT+FS"
        b"H5FCmIcGkn10EGSvjwgHOt9LC/neWignTtqy3IV1dHJjPs5Sfk93FRDWfPLdXOozmeS5WXQtuTjTU4hzfSWEvQyXB2vQUxV9"
        b"M81RXeZjfKA+3tFp9/K0t+co/+NVFrR/SdEeKouJfHn0BWjgBOX+BOGnOQ+bykLQEGeFogA9LPTXRlmoLiojdbAoXg9FYZqI"
        b"d1dBmIsGbMy0kG0mjQfU7+8msvEgQx2nAqURH6ADfpobzMPtkZgWivkZcfByNEOIpSoKiJNqgTGa4i3RkeuB4SWJONVdKMzx"
        b"OfK7c5uKMEaYx/opNk/l/fJQDQYWJbzK8TEw/SH+35zklLZ/RQZuVBvgVZUkXtXKYHyeDLbEmuEQeV4XzSu10eaEWZdyroPS"
        b"UD3Ux+qhKVGfcDP5VEWkuzrcrDXBV1aCuCIbs41U0Rooj+dpyrgWw0apAxuGfvYwCnCCTpwb4nIEWN2cjVVLCxETHQwXc6oh"
        b"bx3URRqjPtoETXGmWEOzwfamOIxuLMCFLRXkU2VC/OcHCPtgFfaumo/iULPIT9ACP1sy13bpRIU6XlUSfprbzybKYAX13uoY"
        b"C6HOCwh3ebghmhKM0DBXX5jvzEB1xHtrwtNWC5p8JcgosSFqxMdsNz1Ix5hCI4h6VigH+R48zDE3gaWlNWysbGFmbw2daAfY"
        b"CxxQkBuJtpYCuLiZws1CCYtzo9C7sR3LqrJRG2eDhhhjtGU6YmtdJI5tyMN54mF8G3l1VyFqY+1rPtUM0DBn9qzbRUovJssl"
        b"8KpaGqfi5VBlz0GesMZ1UCUwwOKUOaiI1EahQAdJ/lrwsdOAoTYfbC4XYno8iHrqQS7BEpqZDuDHOICX4ArDJBdoJrrCRuAO"
        b"cxtLGFuawybIDRqJbuCnO0Ezzh7mkY4IyozBkg1rcOTkaew9dgpbdh/E2o71qM9NpO+0wCLSxMp0B/RXhQn9f1mm9+ZPOfv1"
        b"pzk43C/hvn5ZJo6XlYQ/Tg4VhD+XvH2BmxoyPdRQFGWAeUF6CHPTga2pFjhcRYipUbgaQCbJCjoFTnAo9IJHnBfl2B7aNnNg"
        b"HGkH/XnO4CfYQiXWDioJjrDLCoV2nAd8Mr3hmuIBXqwT2rvXY+ziRYyeG8PuA4exeWgYXZuH0Nk/hDWrVyMnzF7ok8vmOZI3"
        b"JGBkScLJ3tJg2x+KuynR9g8H1yyoPrk26/XdEtrZi1l4WS6NM5T/SgdFJDiqwNtJFUYmGvC004ObrR44VN8sFTYkPI0gS/OB"
        b"WoY9HMq84ZvhCy9/wuTqAXMLa6iqaUJDSwsGjsbQn2sLDTpPr9ADRhleMAxzharAFuGlaYgmrQelRiApPw0dG9djeGQfBodH"
        b"sHXHMFa1tSEyPASpgbboLA4S7h1M/z3Rno7Dq1KwvSF6dcs8V6mPwT7UEOt4siv/3PWddThDHnNroYpwT39RKkk9XBpDmc5Y"
        b"Xi5ANOVUP9gCEoRZkqsABRdjSEWZQSHREmrZLrAtD4RlsBPVth3VsQccnV1gbmkFgznG0DM0grqGNjRN9YS5V8/zglWMBwL9"
        b"/NDSugTHTo9i9PRprN64AfHpyXD1dEFMTCSWLl+C9PRUOFoaIj/GiebNNJxYR7MnzWiHV6XiEM1eh1fPw8l1Gdi3LOnu5irB"
        b"3ABD1vf6bXFPU5wo9dLWMdo1GB8dY/bProW4VqiO57SrPy+SwKUUaezOcsIFmi2O0ffVFXtB0tcInFA7GIS7QCPPHfr0N5Py"
        b"ANjUhyMgNxyubo6wINx2Do5wcHIWcmBoZARrWws4xlDN57hCJdcVdjT3DWztw63rV3B27Az2HtyPPftGsG79OpSUlcHS2hJ+"
        b"7rbIoj65a2kKznbl4ujadBxdk4ajhP9IW6ow9wwPh2n/PEZ/HyU97F2auHdLrWDOh3tx/83vF5/318Xtnxiuwzh56bk+mnuY"
        b"3bOnBOMLDfAsj7lXIYEbGTLYlWCCk90LsYvm7q1VArSXhSI63QOG1mZwFPgiiK7NfnEYbBpD4LhYgNCGWIQmBsHB3g7Gxqaw"
        b"Ib/zJN9zzPeDDmEPqUpC9opKOOWFwycxEBW1Zdi1cwiDgwPo6FiD+vo6ONpZoiDBG7tb0zHWQ/MPzVzH2jNwbC3Fmgwh1qOU"
        b"9yNMEPbDq5jnpA2azY9TXbRmeIz8b7+llYSbW6zK8d1/aE02LlEvYWaJM33lOFdmI7xX8SRXHPdzaTePUMMIzdt9NPf0lgRj"
        b"V0MMRuk6NtUnIFXghfDwQMSUJ8OtOQ7WzQJYNQlgvygCbgvDIOlmBMfcQNjVhcCrNhYru5bj8K4dOHLgAHbs3onSxgo4ejmR"
        b"VmxRWlaM0CA/RHlbYKAhgXDn43RnNkZp5jxB+I93ZL3nYEoDU8epGGV2EvKEtXn+L4pDzCozbLRmfZ8asJw27eelYabhG4rD"
        b"Lp8k7Y8P1eL0Ij88mk+7KxMFMjgoYKM7xxPr83wIfxD20753kubBMWb27i3E+spYzA3xRHxKNHyK42BAHNnRDqFXHQpN4syw"
        b"JgROtLv09XXj+rlTGDtxGPtHhrFnzy70dG9AY3MDXFzsER1gj566uTjfR/NebwFObczBKfoe5j7T6PoF73nIeh+UZ+LiJD1n"
        b"XussDUVpuEVngp3qR+3BAjPJr6ujbRZuqo19crI1Effmy+BxJuHPIQ9MkMcagSHWzPfEFuq7J+g6znTTbE66PEf4xwdKhPPp"
        b"2op4hHs7w4B8yrJFAMfqMOgUhWDOonC4VAiQnBKPhkXV2LNrO/bsHETbyqVY0tKA1ChfdNbE4/ymQlygPe5sz0KcpV3zTHce"
        b"+VGukIeTG6burZ7cMJ/4mC/UxenOXNqFYlATa38gyUnd+lP0/3R3VU5DtGX3pXRFPMlg4VGGGCayFNDlz8OKNBfsIO2fIdxn"
        b"md2DmcWF83gRLtAOemVbOe0rxVi5NBnOpcHQCXeGjbsLvBdEwqYwFEmp0UhKiUBQiJ+Qh6qCNLTkBuM0zfeXtlYIP+sc7Tvn"
        b"epgoFPLLcHCmi3jYSDwQ3jPEB8P5riXJaEl1Q46PXhY1vZ9/yhmoKNJee3+qNp6ks/AgVQyPsuWwP1wBy2ItsbslQXid55no"
        b"KxbGBdpDLtIsfnGgAhfJS69tq8Ap2tlW1CXDxcsWOgE2MFvgD3dfRwSEOCM6zhNtlfE42VWEK9R3mJyfZ+Z5Zo+lHWeM4aD3"
        b"PQekA2GQF5zvW4hDHdm0H/qgwEMb+QFGtG/rcj/1/b/mDA/t3nQb3EmRwv1kcTxIF8eVdA7WBqhh1+IEXCS8F2jnvDAwFRe3"
        b"VL4P4oDyOE7B3M+/NlSFE4ShgnZZW8Jv6W6KxpIIjJJGxgdKp/ijzznP7HH9pX/ik9HTn7TQO1UTp3qLsKEsAsU0g1VoTkcF"
        b"7cuVMdbfFAQYKn9q/EsynFU3FPjidKIyHhD+e8ks3M9WwM5AOXTleuPqjhraPd7jpXwzmJnnzN+mohrjlNdx0gEzU13aWo3K"
        b"JCcsop7J3J8Zp3PHmDwzORdy+R5//3sdvOfhIsMR8bu1OQUV/kYo0pqNxWq/x1ILCVREmKNurt3bAoEZ51PjX5zkrNRbJXg3"
        b"mGGJ2/Es2t0lSAcSuJzMRoONDFYXBNG8UIqr22uE91wYzJcGqylq3h8paCe/PtyAo52FtJuaozrcGHne2igJt8Dhjhzh7jb2"
        b"XvNCLQljigNGX4yG9qzMRF2MHfINJVGr+hWWa3+N9SYz0OirhfoEBzQmOUwWhpnJfWr89SmO8psqw173lgXhRAwH92JEcSee"
        b"6iBNFnsDpLHQXhlVMbbY1pgk7JfXdi3Cle11uEzPmXsRzPHG7gbsX5NDNToHyfYq1DucURU2B7EWiuRZ+jTPzRPOHBdo5vhQ"
        b"A4yHMH5wdF0+lmb5Is1GGfn8r7GUcLcZTEe/zWx0usiiNsYGTUmOaEpxepHtZyy835Odnf35/zTvfZ/d/8NnlEU7y/VVC15s"
        b"rhVgIMse1yJEcZu5hxXHwu1kGXTas1Dmq4fiEGM0p7hg3+psXBtuxPVd9biyow7Xdzdh+5J5WOCpiwxnDZTR/t9d5IX6SBPk"
        b"U93OteYi3VUdfdXRQs0w9XOJcJ/ZVIp1RaFY4GOAZGtlFGrMRNucmeg0nYFBRxGMeIpjcbA+FiU6oDnZkfLv9Cze3UR+Gp//"
        b"U+a3yB/AgRA7Pyzsp9PY7J+lhtqy+6ojnm+m/t1bGYbheE1MCGbiVoQI7sSK4UqcFFZYslAeYIDCICMU+BuA5kiM9hTj+p5m"
        b"dJZHIdtTh0KbNK+HpYk26C/3p93dFGWBesj20ESqAx/pLupoLwzAWdLA1sZEFIWYItlJDfPseCjREUGHuQg2Wc3CsBsLJwKl"
        b"0eGrgrp4O8JvR/l3QEOi/VM/S32elIbGv2m5uv7S0NDwJ+85+D/jZ95L8QtZHZ3fGBvryizN8riwrSYMm2vC0b3QF0cE8pgI"
        b"m4mb4bNxi7RwIUoSKyxIB55aWEg6yCM9VEdaYBl5XIGfHkoCDVFCea8KM8H6HDcMVAaiMdYMVSEGqAjSRw5xkOmmjvluGqgU"
        b"mNNzTSQ5qiLdWgnVBqLothXHNgcR7KWcnw6Xx1Z/RdRFW6Ge9udGwr840R55QSbn1NXVuUra2l9raFj+m6ur688o/uUj8H/+"
        b"Ab+yoeFvZbhas7Q1VF0yAi2G1uR6v9tKPPRku2I0WAK3iIProbNxQyCCy1ES6LEXQZW9IooDjVAcbIyaSFM0z7VGY4wl6qPM"
        b"sSzJFr1F3lP4Y8xQE2qA2jBDVJCOC8gPc4m/VMo54xF5ZjKkK8LtKo2dzmI44CWOMzR37A5WRG2I0dR9sHhrlISZvQmx1R7i"
        b"cbm+0hxNeR5PZyafb/KFpaXlzz8S/2fM+5j3Ewe/5unpfcVRUxOZLsFWs9JXyyyKtDm7sdgfm+Y7YjRIHLdCiYMQ4iB0Fm5G"
        b"sXDYVwxtNhKodKXeHGqCpgRbrEx3wuoMZ3TmuqO/xAcDFYFoijZDXbghGiLmoE5gJLyflkpaz7WQwzIbSWzzlMMeL2nscRXF"
        b"IS8WzoazsSeYi9oAXdTGWqFCYIZYF93Temq8HFEZRRMZtjqXw+dLcjQ0/qhDumXy/5H6F/rnBw1oUD0xmuLxtMVYMnw5ESm2"
        b"uY+1dlNNkuO9rgx7HA+Wwo3g6cTBLFwLJl8IF8FV0sJBPwl0OktjiZsyWkINsSrFDp35nugt9kVvaQDpwQRVwXqo8tMkrrho"
        b"clZAvz8XJ+I1cDqaiyPeLBxwE8FRHxbGBArYEchFTQBzb90cqZ76E1a6qi0sGbaHuIKSHltZTZmtoiUlz+fPYHLPXDdz/T+g"
        b"B3z2XQ4YPvl8wz8oaWjMZr5nphSXx+FwfaM9jPub46wm94Yp4mrgdOJhhpADJpiauB4tRd4gi+NUsyOhHOwU8LAzWgM74rQw"
        b"EM7DDoEKDsWr43y6Hm7mzsHNDE1ciZDC+YBZOOMngrOkrzNhcuj25aIiQB+ZPgbP3E3Ue2UVuAJxKa6ZHEdZW5ajoiSrpC7+"
        b"oe4/Fjsw7TMm/ux9wlpgtGRmZvYrRV3dL/l8vRmKamoSClw19leibF09LdXkeT7GR9uDmN8zWLgexGhhJq4GzcKVQDoGky7C"
        b"RYVc3IiXx81EDm4mczGRqiKMmwmKuBYlhcvBs3EpcAbFbFwJIT8JE8c+mjFbvFSQ5an9TaCV5kEVZeUMUWmujZwcz0CWw1OV"
        b"5qjIczhqIuR7v2dq9Ts1/1F5f4//v/QDpqdqaWn9ktEX4wlsPl9UUZEvJyWvpDJLgmNtZahRleOpe607QBnH/Vi47D8DN4Km"
        b"tHCVcF0J+BDT6bXpwteZ4yX62+UghqfZdO5sjAeJYh/VzkoPDvLcNSCw1RjXU+XVsGSUPGTkeSYfci6jqEaOpDaduR4tLddf"
        b"fqfnf8rHZ39eDwzHH7Qgy+PNlOOqyygqqvDFpRX1JeWU/F3NtNble+s9YfQw6COLo94iOO87hftaIBMzcJ2JIKoVisuEf8xv"
        b"Jg56zkaXiwRqHNnIcVFFrL36fSsdlXZJOcVwCXlla1k214jJuQxxrqREdail9btPkfOP6Q3/oQX+F0pK2l9zOHxJeSW+irwi"
        b"T19MmmPN5XJTg+x09hSHmLxpZnpggBZavZXR7qmADW40M7pKoY3mxhZbCVRZSyPfRgGZNEczM0Cik/orJ0PeTgUFpXSWDNdd"
        b"RoFnKcPm6jI5l1PWZPF4el99qPMfOOd9jA7+U3+QIu6V3muByYkCl8tmOJBjK9mKSLMDdFR5tYnu+ucXUZ9uSbZDfbwNFtHM"
        b"0pLqiDw/8jN3LWR5aCHPR5uOmt8GmKuc5isrVYnJKgVLs5WcZeQVTeSpvthsFSlG68rKhr/l29r+63dmm7/m/2/7TzXBJi0y"
        b"mmT8iHxBkcNRNpSW4zqJyyhG2xqot5VFWt3pLaLeX+ZH808wzX+WqAk3QhX1xnhHzZtG6rxWOjdKWk7JmdE6m83jMr7O9HOG"
        b"X6bm3s8kP/kr4/4feeDzbf+VmRkYnSorK7MYLsTklLXlyBvCnAw2Lkl1fr6tOgSL460o57qPnY34q6VkOT7CPk6YFd/7GtXX"
        b"7xidM/n+gPtH0voP4kHoD7Q7CeuTrp2ZHXQpfwwfX4hwJLVVeb6pPmb9AgftXmVFRa8/ykzhZV5n8sycz+SaeX8YfQ7zeX/j"
        b"uP9bn2RyxnAh1AVxweBisw1/Pe03Mn+YNp33FbNfMXgZH2deZzAztf1nuf57/z+sf+JCyAc/TLifM/Hex3724bX3nvb5tH/M"
        b"x2f/S/zz8f/5AXz2Y/x/deY7GG/5dwN3WpE="
    ),
}


def _chunk(tag, data):
    return tag + struct.pack('>I', len(data)) + data + bytes(len(data) & 1)


def _state(pixels, selected):
    argb = bytearray()
    planes = [bytearray(512), bytearray(512)]
    for i, (r, g, b, a) in enumerate(struct.iter_unpack('4B', pixels)):
        # OS4 stores two independent states. Shade the selected state.
        if selected:
            r, g, b = r*3//4, g*3//4, b*3//4
        argb.extend((a, r, g, b))
        if a >= 128:
            pen = 2 if r+2*g+b >= 620 else 3 if b > r else 1
            for bit in (0, 1):
                if pen & (1 << bit):
                    planes[bit][i//8] |= 128 >> (i % 8)
    image = struct.pack('>hhHHHIBBI', 0, 0, 64, 64, 2, 1, 3, 0, 0)
    data = zlib.compress(argb, 9)
    return image + b''.join(planes), _chunk(b'ARGB', struct.pack('>IIH', 1, len(data)-1, 0) + data)


def _utility(name):
    """64 px utility glyphs, serialized with the same two states as the other icons."""
    pixels=bytearray(64*64*4)
    def box(x,y,w,h,colour):
        for row in range(y,y+h):
            off=(64*row+x)*4
            pixels[off:off+4*w]=bytes((*colour,255))*w
    blue,white,cyan,red=(13,36,72),(243,250,255),(39,217,225),(255,82,86)
    box(4,10,56,46,blue)
    box(8,6,48,54,blue)
    box(9,10,46,3,cyan)
    if name=='PiRamTest':
        box(9,22,46,20,cyan)
        for x in range(12,53,11):
            box(x,25,8,13,blue)
            box(x,42,6,5,white)
    elif name=='PiBench':
        for x,h in ((13,10),(24,17),(35,23),(46,31)):
            box(x,47-h,7,h,red if h==31 else cyan)
        box(11,49,43,2,white)
    elif name=='GuestBench':
        for i in range(9):
            for y in (22+i,38-i):
                box(14+i,y,5,4,white)
        box(30,40,19,4,cyan)
    elif name=='amigentd':
        box(16,34,32,3,cyan)
        box(30,25,4,12,cyan)
        for x,y in ((23,17),(8,36),(38,36)):
            box(x,y,18,14,white)
            box(x+3,y+3,12,8,blue)
            box(x+6,y+14,6,3,cyan)
    elif name=='Install-Amelinium':
        box(28,18,8,18,cyan)
        for i in range(12):
            box(18+i,31+i,28-2*i,1,cyan)
        box(13,46,38,5,white)
        box(13,40,4,6,white)
        box(47,40,4,6,white)
    elif name=='AmiPiHDD':
        for y in (18,35):
            box(12,y,40,14,white)
            box(16,y+5,18,4,blue)
            box(43,y+5,5,4,red if y==18 else cyan)
    else:
        raise KeyError(name)
    return pixels


def icon(name, *, tool=True):
    pixels = zlib.decompress(base64.b64decode(ART[name])) if name in ART else _utility(name)
    if len(pixels) != 64*64*4:
        raise ValueError(name)
    normal, a = _state(pixels, False)
    pressed, b = _state(pixels, True)
    header = bytearray(78)
    struct.pack_into('>HH', header, 0, 0xe310, 1)
    struct.pack_into('>HHHHHII', header, 12, 64, 64, 6, 1, 1, 1, 1)
    header[48] = 3 if tool else 4
    struct.pack_into('>II', header, 58, 0x80000000, 0x80000000)
    struct.pack_into('>I', header, 74, 65536)
    default = b''
    if not tool:
        struct.pack_into('>I', header, 50, 1)
        default = struct.pack('>I', 8) + b'C:IconX\0'
    face = _chunk(b'FACE', bytes((63, 63, 2, 0, 0, 1)))
    return header + normal + pressed + default + _chunk(b'FORM', b'ICON' + face + a + b)


if __name__ == '__main__':
    import sys
    from pathlib import Path
    for name in ART:
        if name != 'AmiPiPlay' or '--play' in sys.argv:
            Path(name+'.info').write_bytes(icon(name, tool=name != 'UpdateStatus'))
