<!-- You can use, redistribute, and/or modify this source code under
     the terms of the GPL-3.0 license that can be found in the LICENSE file. -->

<!-- Rime's mark, from resources/branding/logo.svg, in place of Helium's logo.
     It takes the same props as HeliumLogo from @imput/helium-prism and draws
     in the current color. -->
<script lang="ts">
    import type { ClassValue } from "svelte/elements";

    type Props = {
        height?: string;
        class?: ClassValue;
    };

    let { height = "28px", class: className }: Props = $props();
</script>

<span class={["rime-logo", className]} style:height aria-hidden="true">
    <svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100">
        <path fill="currentColor" d="M62.58 86.98L53.62 98.25A4.62 4.62 0 0 1 46.38 98.25L37.42 86.98A4.62 4.62 0 0 1 36.42 84.1L36.42 15.9A4.62 4.62 0 0 1 37.42 13.02L46.38 1.75A4.62 4.62 0 0 1 53.62 1.75L62.58 13.02A4.62 4.62 0 0 1 63.58 15.9L63.58 84.1A4.62 4.62 0 0 1 62.58 86.98ZM88.32 57.6L93.6 70.99A4.62 4.62 0 0 1 89.97 77.26L75.74 79.39A4.62 4.62 0 0 1 72.75 78.82L13.67 44.71A4.62 4.62 0 0 1 11.68 42.4L6.4 29.01A4.62 4.62 0 0 1 10.03 22.74L24.26 20.61A4.62 4.62 0 0 1 27.25 21.18L86.33 55.29A4.62 4.62 0 0 1 88.32 57.6ZM75.74 20.61L89.97 22.74A4.62 4.62 0 0 1 93.6 29.01L88.32 42.4A4.62 4.62 0 0 1 86.33 44.71L27.25 78.82A4.62 4.62 0 0 1 24.26 79.39L10.03 77.26A4.62 4.62 0 0 1 6.4 70.99L11.68 57.6A4.62 4.62 0 0 1 13.67 55.29L72.75 21.18A4.62 4.62 0 0 1 75.74 20.61Z" />
    </svg>
</span>

<style>
    .rime-logo {
        display: inline-flex;
        color: currentColor;
        flex: 0 0 auto;
        width: auto;
    }

    .rime-logo svg {
        display: block;
        width: auto;
        height: 100%;
    }
</style>
