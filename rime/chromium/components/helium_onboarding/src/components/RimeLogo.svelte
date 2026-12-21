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
    <svg xmlns="http://www.w3.org/2000/svg" viewBox="9 9 82 82">
        <path fill="currentColor" d="M55.50 50.00L55.50 17.00L50.00 9.00L44.50 17.00L44.50 50.00ZM52.75 45.24L24.17 28.74L14.49 29.50L18.67 38.26L47.25 54.76ZM47.25 45.24L18.67 61.74L14.49 70.50L24.17 71.26L52.75 54.76ZM44.50 50.00L44.50 83.00L50.00 91.00L55.50 83.00L55.50 50.00ZM47.25 54.76L75.83 71.26L85.51 70.50L81.33 61.74L52.75 45.24ZM52.75 54.76L81.33 38.26L85.51 29.50L75.83 28.74L47.25 45.24Z" />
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
