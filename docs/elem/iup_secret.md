## IupSecret

Creates a source of secrets kept in the keyring of the system. Reports the result of every request through a callback.
Each element should be destroyed using [IupDestroy](../func/iup_destroy.md).

Not supported in WebAssembly.

### Creation

    Ihandle* IupSecret(void);

**Returns:** the identifier of the created element, or NULL if an error occurs.

### Attributes

**SERVICE** (non-inheritable): Service of the item of STORE, RETRIEVE and REMOVE. UTF-8, not empty.

**ACCOUNT** (non-inheritable): Account of the item of STORE, RETRIEVE and REMOVE. UTF-8, can be empty.

**STORE** (write-only) (non-inheritable): Stores the data for SERVICE and ACCOUNT, replacing the secret already stored for them.
The data is copied and is not kept in the attribute table. NULL stores an empty secret. Set binary data with [IupSetAttribute](../func/iup_setattribute.md).

**STORESIZE** (non-inheritable): Size in bytes of the data of the next STORE. When not set, the data is a NUL-terminated string.
Reset by STORE.

**RETRIEVE** (write-only) (non-inheritable): "YES" reads the secret of SERVICE and ACCOUNT.

**REMOVE** (write-only) (non-inheritable): "YES" removes the secret of SERVICE and ACCOUNT.

**MASTER** (write-only) (non-inheritable): Reads the master secret of the application named by the value: 32 bytes, created on the first request. UTF-8, not empty.
Not returned by RETRIEVE.

**AVAILABLE** (read-only): Returns "YES" if the system has a keyring, "NO" otherwise.
In Linux and BSD, it needs the Secret Service on the session bus, or the Secret portal inside Flatpak and Snap.

**ERRORMESSAGE** (read-only): System error text of the last request that completed with "FAILED".

### Callbacks

**SECRET_CB**: Called when a request completes.

    int function(Ihandle *ih, char *request, char *status, void *data, int size);

**ih**: identifier of the element that activated the event.\
**request**: "STORE", "RETRIEVE", "REMOVE" or "MASTER".\
**status**: "OK", "NOTFOUND", "LOCKED" (the keyring stays locked or access was denied), "UNSUPPORTED" (no keyring or no access to it) or "FAILED".\
**data**: the secret for RETRIEVE and MASTER when status is "OK", NULL otherwise. Cleared after the callback returns.\
**size**: size of data in bytes.

**Returns**: IUP_CLOSE will be processed.

Requests of one element run one at a time, in the order they were set, and SECRET_CB is called in that order.
SERVICE and ACCOUNT are read when the request is set. A request can be set inside SECRET_CB.
A request waits until the user answers the unlock or access prompt of the keyring.
Requests not completed when the element is destroyed are dropped without a callback.
SECRET_CB is called from the main loop on every driver.

### Notes

- Linux and BSD: Secret Service items with the attributes "service" and "username" in the default collection. A locked collection asks for its password. Inside Flatpak and Snap, MASTER uses the Secret portal; STORE, RETRIEVE and REMOVE need access to the Secret Service.
- Windows: generic credentials of the Credential Manager. A secret larger than 2560 bytes is split over several credentials.
- macOS: generic passwords in the login keychain. Reading an item stored by another program, or by another unsigned build, asks the user.
- iOS: generic passwords in the keychain of the application.
- Android: values encrypted with an AES key of the Android Keystore, in a private file of the application that is not backed up.
- Haiku: keys of the master keyring. The key store asks the user once for each kind of access (read, add, remove) of an application. An empty secret cannot be stored: STORE completes with "FAILED".

### Examples

[Browse for Example Files](../../examples/)

### See Also

[IupClipboard](iup_clipboard.md), [IupLocation](iup_location.md)
