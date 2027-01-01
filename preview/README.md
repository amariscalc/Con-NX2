# Con-NX2 0.0.8 experimental

NUPlay downloads the numbered parts and verifies the assembled NRO. Live gameplay remains unverified. From this directory use the following commands to reconstruct the client and accompanying sources and licenses.

    cat nro8.* > con-nx2.nro
    echo 'b5045688df95ec865752bbe64f4b0392a74fb773e6c65b4a878cedc158563e83  con-nx2.nro' | sha256sum -c -
    cat src8.* > source-and-notices.zip
