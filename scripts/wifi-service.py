import os
import plistlib
import shutil
import sys
import tempfile
import uuid

PROTOCOLS = {
    "DNS": {},
    "IPv4": {"ConfigMethod": "DHCP"},
    "IPv6": {"ConfigMethod": "Automatic"},
    "Proxies": {"ExceptionsList": ["*.local", "169.254/16"], "FTPPassive": 1},
    "SMB": {},
}


def load(path):
    with open(path, "rb") as f:
        return plistlib.load(f)


def wifi_interfaces(config):
    path = os.path.join(config, "NetworkInterfaces.plist")
    if not os.path.exists(path):
        return []
    return [i for i in load(path).get("Interfaces", []) if i.get("SCNetworkInterfaceType") == "IEEE80211" and "BSD Name" in i]


def save(prefs, path, backup):
    shutil.copy2(path, os.path.join(backup, "preferences.plist"))
    fd, tmp = tempfile.mkstemp(dir=os.path.dirname(path), prefix=".preferences.")
    with os.fdopen(fd, "wb") as f:
        plistlib.dump(prefs, f)
        f.flush()
        os.fsync(f.fileno())
    shutil.copymode(path, tmp)
    os.replace(tmp, path)


def main():
    if len(sys.argv) != 3:
        sys.exit(f"usage: {sys.argv[0]} <SystemConfiguration-dir> <backup-dir>")
    config, backup = sys.argv[1:]
    path = os.path.join(config, "preferences.plist")
    if not os.path.exists(path):
        print("no network configuration yet: configd gives every interface it finds a service when it writes the first one")
        return
    wifi = wifi_interfaces(config)
    if not wifi:
        print("no Wi-Fi interface in NetworkInterfaces.plist: boot PureDarwin once with the Wi-Fi driver, then run this again", file=sys.stderr)
        return

    prefs = load(path)
    current = prefs.get("CurrentSet", "")
    set_id = current[len("/Sets/"):] if current.startswith("/Sets/") else current
    if set_id not in prefs.get("Sets", {}):
        print("preferences.plist has no current set, left as it is", file=sys.stderr)
        return
    services = prefs.setdefault("NetworkServices", {})
    network = prefs["Sets"][set_id].setdefault("Network", {})
    linked = network.setdefault("Service", {})
    order = network.setdefault("Global", {}).setdefault("IPv4", {}).setdefault("ServiceOrder", [])

    added = False
    for interface in wifi:
        name = interface["BSD Name"]
        if any(services.get(sid, {}).get("Interface", {}).get("DeviceName") == name for sid in linked):
            print(f"{name} has a network service already, left as it is")
            continue
        label = interface.get("SCNetworkInterfaceInfo", {}).get("UserDefinedName", "Wi-Fi")
        sid = str(uuid.uuid4()).upper()
        services[sid] = {
            **PROTOCOLS,
            "Interface": {"DeviceName": name, "Hardware": "AirPort", "Type": "Ethernet", "UserDefinedName": label},
            "UserDefinedName": label,
        }
        linked[sid] = {"__LINK__": f"/NetworkServices/{sid}"}
        order.append(sid)
        added = True
        print(f"{name}: network service {sid} with DHCP, last in the service order")

    if added:
        save(prefs, path, backup)


main()
