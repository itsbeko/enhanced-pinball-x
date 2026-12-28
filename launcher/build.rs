fn main() {
    println!("cargo:rerun-if-changed=logo/epx.ico");
    #[cfg(windows)]
    {
        let mut r = winresource::WindowsResource::new();
        r.set_icon("logo/epx.ico").set("ProductName", "Enhanced Pinball X").set("FileDescription", "Enhanced Pinball X");
        r.compile().unwrap();
    }
}
