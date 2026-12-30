//! Gives the Windows executable its icon (assets/posy.ico, drawn by tools/make-icon.js).

fn main() {
    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rerun-if-changed=../assets/posy.ico");

    #[cfg(windows)]
    {
        let mut resource = winresource::WindowsResource::new();
        resource.set_icon("../assets/posy.ico");
        resource.set("ProductName", "Posy");
        resource.set("FileDescription", "Posy");
        if let Err(error) = resource.compile() {
            // The app still builds and runs without its icon.
            println!("cargo:warning=Could not add the icon to the executable: {error}");
        }
    }
}
