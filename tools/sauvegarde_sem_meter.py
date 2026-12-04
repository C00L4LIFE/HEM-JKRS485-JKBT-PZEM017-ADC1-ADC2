"""Sauvegarde vérifiée de la flash d'origine du SEM-Meter (ESP32-S3).

Lecture seule : ce script n'écrit jamais dans la carte.

    python tools/sauvegarde_sem_meter.py            (port détecté)
    python tools/sauvegarde_sem_meter.py COM5
    python tools/sauvegarde_sem_meter.py COM5 115200    (si la lecture échoue)

La copie contient le Wi-Fi et les identifiants de la carte : elle va dans
sauvegardes/, ignoré par git. Le .bin n'apparaît qu'une fois la copie vérifiée.
"""

import hashlib
import sys
import time
from datetime import datetime
from pathlib import Path

import esptool
from serial.tools import list_ports

DOSSIER = Path(__file__).resolve().parent.parent / "sauvegardes"
BLOC = 0x10000


def choisir_port():
    # Sans VID = port Bluetooth ou port série interne, jamais un adaptateur USB
    ports = [p for p in list_ports.comports() if p.vid is not None]
    if len(ports) == 1:
        return ports[0].device
    if not ports:
        sys.exit("Aucun adaptateur USB-série détecté.")
    for p in ports:
        print(f"  {p.device} : {p.description}")
    sys.exit("Plusieurs adaptateurs : indique le port, par exemple COM5.")


def preparer(esp, baud):
    esp = esptool.run_stub(esp)
    if baud > 115200:
        esp.change_baud(baud)
    esptool.attach_flash(esp)
    return esp


def lire(esp, port, baud, adresse, taille):
    """Lit une zone. Par USB, certains contenus coupent le transfert : on se
    reconnecte et on relit la zone en deux moitiés. Renvoie (esp, données)."""
    try:
        return esp, esp.read_flash(adresse, taille)
    except (esptool.FatalError, OSError):
        if taille <= 64:
            raise
    esp._port.close()
    time.sleep(0.5)
    esp = preparer(esptool.detect_chip(port), baud)
    esptool.detect_flash_size(esp)
    moitie = taille // 2
    esp, debut = lire(esp, port, baud, adresse, moitie)
    esp, fin = lire(esp, port, baud, adresse + moitie, moitie)
    return esp, debut + fin


def sauvegarder(port, baud):
    with esptool.detect_chip(port) as esp:
        if esp.CHIP_NAME != "ESP32-S3":
            sys.exit(f"Puce {esp.CHIP_NAME} : ce n'est pas le SEM-Meter (ESP32-S3).")
        if esp.secure_download_mode:
            sys.exit("Lecture bloquée par le fabricant : ne flashe pas cette carte.")
        chiffree = bool(esp.get_flash_encryption_enabled())
        signee = bool(esp.get_secure_boot_enabled())
        mac = "".join(f"{o:02x}" for o in esp.read_mac())

        esp = preparer(esp, baud)
        taille_txt = esptool.detect_flash_size(esp)
        if not taille_txt or not taille_txt.endswith("MB"):
            sys.exit(f"Taille de flash inconnue ({taille_txt}) : vérifie le câblage.")
        taille = int(taille_txt[:-2]) * 1024 * 1024

        print(f"\nCarte {mac}, flash {taille_txt}. Lecture en cours...")
        data = b""
        for adresse in range(0, taille, BLOC):
            esp, bloc = lire(esp, port, baud, adresse, BLOC)
            data += bloc
            if len(data) % (1024 * 1024) == 0:
                print(f"  {len(data) // (1024 * 1024)} / {taille_txt}", flush=True)
        if len(data) != taille:
            sys.exit("Lecture incomplète : recommence à 115200.")

        # La puce relit sa flash et en calcule elle-même l'empreinte
        print("Vérification par la carte...")
        if esp.flash_md5sum(0, taille) != hashlib.md5(data).hexdigest():
            sys.exit("ÉCHEC : la copie diffère de la carte. Recommence à 115200.")
        # 0xE9 = bootloader, AA 50 = table des partitions
        if not chiffree and (data[0] != 0xE9 or data[0x8000:0x8002] != b"\xaa\x50"):
            sys.exit("ÉCHEC : contenu inattendu, aucun firmware ESP32-S3 reconnu.")

        DOSSIER.mkdir(exist_ok=True)
        nom = f"sem-meter-{mac}-{datetime.now():%Y%m%d-%H%M%S}.bin"
        fichier = DOSSIER / nom
        temp = fichier.with_suffix(".partiel")
        temp.write_bytes(data)
        sha = hashlib.sha256(data).hexdigest()
        if hashlib.sha256(temp.read_bytes()).hexdigest() != sha:
            sys.exit("ÉCHEC : fichier mal écrit sur le disque.")
        temp.rename(fichier)
        fichier.with_suffix(".sha256").write_bytes(f"{sha}  {nom}\n".encode())
        try:
            esptool.reset_chip(esp, "hard-reset")
        except (esptool.FatalError, OSError):
            pass  # le port USB disparaît au redémarrage ; la copie est déjà sûre

    print(f"\nSAUVEGARDE VÉRIFIÉE : {fichier}")
    if chiffree or signee:
        print("ATTENTION : carte protégée par le fabricant (flash chiffrée ou démarrage")
        print("signé). NE FLASHE PAS notre firmware : la carte ne démarrerait plus.")
    print("Garde une deuxième copie ailleurs que sur ce PC.")
    return fichier


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else choisir_port()
    baud = int(sys.argv[2]) if len(sys.argv) > 2 else 460800
    print("DANGER : les fils de tension (A, B, C, neutre) doivent être débranchés.")
    if input("Sont-ils tous débranchés ? (oui/non) ").strip().lower() != "oui":
        sys.exit("Arrêt : débranche-les d'abord.")
    try:
        sauvegarder(port, baud)
    except (esptool.FatalError, OSError) as e:
        sys.exit(f"\nÉCHEC : {e}\nAucune sauvegarde valide créée.")


if __name__ == "__main__":
    main()
